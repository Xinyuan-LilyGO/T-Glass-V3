#include "AstraGesture3D.h"

#include <algorithm>
#include <cstring>
#include <list>
#include <new>
#include <vector>

#include <Arduino.h>
#include <esp_heap_caps.h>
#include <esp_log.h>

#include "hand_detect.hpp"
#include "hand_gesture_recognition.hpp"

namespace {

constexpr char kLogTag[] = "astra_gesture_3d";
constexpr std::uint16_t kFrameWidth = 320;
constexpr std::uint16_t kFrameHeight = 240;
constexpr std::size_t kRgbBufferSize =
    static_cast<std::size_t>(kFrameWidth) * kFrameHeight * 3U;
constexpr std::size_t kModelWorkspaceMinimum = 280U * 1024U;
constexpr std::size_t kClassifyBurstFrames = 2;
constexpr std::uint32_t kTaskStackDepth = 12U * 1024U;
[[maybe_unused]] constexpr const char *kGestureLabels[] = {
    "one", "two", "three", "four", "five"};

void *allocatePsram(std::size_t bytes) {
    void *buffer = heap_caps_aligned_alloc(16, bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (buffer == nullptr) {
        buffer = ps_malloc(bytes);
    }
    return buffer;
}

} // namespace

AstraGesture3D::AstraGesture3D(AstraCameraPipeline &camera, LilyGo_Glass &glass)
    : camera_(camera), renderer_(glass) {
}

AstraGesture3D::~AstraGesture3D() {
    stop();
}

bool AstraGesture3D::start() {
    if (active_) {
        return true;
    }
    if (!camera_.available()) {
        return false;
    }

    eventQueue_ = xQueueCreate(1, sizeof(GestureEvent));
    observationQueue_ = xQueueCreate(1, sizeof(GestureEvent));
    stopped_ = xSemaphoreCreateBinary();
    rgbBuffer_ = static_cast<std::uint8_t *>(allocatePsram(kRgbBufferSize));
    if (eventQueue_ == nullptr || observationQueue_ == nullptr || stopped_ == nullptr ||
        rgbBuffer_ == nullptr || !renderer_.begin()) {
        stop();
        return false;
    }

    currentDigit_ = astra_gesture::Digit::None;
    digitPending_ = false;
    observationPending_ = false;
    debouncer_.reset();
    stopRequested_ = false;
    available_ = true;
    active_ = true;

    const BaseType_t created = xTaskCreatePinnedToCore(taskEntry,
                                                       "astra_gesture_3d",
                                                       kTaskStackDepth,
                                                       this,
                                                       1,
                                                       &task_,
                                                       0);
    if (created != pdPASS) {
        active_ = false;
        available_ = false;
        stop();
        return false;
    }
    return true;
}

void AstraGesture3D::stop() {
    if (task_ != nullptr) {
        stopRequested_ = true;
        xTaskNotifyGive(task_);
        if (stopped_ != nullptr) {
            xSemaphoreTake(stopped_, portMAX_DELAY);
        }
        task_ = nullptr;
    }

    active_ = false;
    available_ = false;
    currentDigit_ = astra_gesture::Digit::None;
    digitPending_ = false;
    observationPending_ = false;
    if (eventQueue_ != nullptr) {
        vQueueDelete(eventQueue_);
        eventQueue_ = nullptr;
    }
    if (observationQueue_ != nullptr) {
        vQueueDelete(observationQueue_);
        observationQueue_ = nullptr;
    }
    if (stopped_ != nullptr) {
        vSemaphoreDelete(stopped_);
        stopped_ = nullptr;
    }
    releaseBuffers();
    renderer_.end();
}

void AstraGesture3D::update() {
    if (!active_ || eventQueue_ == nullptr || observationQueue_ == nullptr) {
        return;
    }

    GestureEvent observation;
    while (xQueueReceive(observationQueue_, &observation, 0) == pdTRUE) {
        observationDigit_ = astra_gesture::digitFor(observation.category, observation.score);
        observationAt_ = observation.timestamp;
        observationPending_ = true;
    }
    GestureEvent event;
    while (xQueueReceive(eventQueue_, &event, 0) == pdTRUE) {
        const astra_gesture::Digit digit =
            astra_gesture::digitFor(event.category, event.score);
        if (!debouncer_.accept(digit, event.timestamp)) {
            continue;
        }
        currentDigit_ = digit;
        digitPending_ = true;
        renderer_.setDigit(digit);
        Serial.printf("gesture=%s score=%.3f digit=%u ui_frame_age=%lums\n",
                      event.category,
                      event.score,
                      static_cast<unsigned>(digit),
                      static_cast<unsigned long>(millis()-event.timestamp));
    }
}

void AstraGesture3D::render() {
    if (active_ && currentDigit_ != astra_gesture::Digit::None) {
        renderer_.render();
    }
}

bool AstraGesture3D::isActive() const {
    return active_;
}

bool AstraGesture3D::isAvailable() const {
    return available_ && renderer_.available();
}

AstraGestureDigit AstraGesture3D::currentDigit() const {
    return currentDigit_;
}

bool AstraGesture3D::takeNewDigit(AstraGestureDigit &digit) {
    if (!digitPending_) {
        return false;
    }
    digit = currentDigit_;
    digitPending_ = false;
    return digit != astra_gesture::Digit::None;
}

bool AstraGesture3D::takeObservation(AstraGestureDigit &digit,std::uint32_t &at) {
    if(!observationPending_) return false;
    digit=observationDigit_; at=observationAt_; observationPending_=false;
    return true;
}

void AstraGesture3D::taskEntry(void *context) {
    auto *gesture = static_cast<AstraGesture3D *>(context);
    if (gesture != nullptr) {
        gesture->run();
        if (gesture->stopped_ != nullptr) {
            xSemaphoreGive(gesture->stopped_);
        }
    }
    vTaskDelete(nullptr);
}

void AstraGesture3D::publishObservation(const char *category,float score,std::uint32_t capturedAt) {
    if(!observationQueue_) return;
    GestureEvent event;
    if(category) std::strncpy(event.category,category,sizeof(event.category)-1);
    event.score=score; event.timestamp=capturedAt;
    xQueueOverwrite(observationQueue_,&event);
}

void AstraGesture3D::run() {
    dl::image::img_t image = {
        .data = rgbBuffer_,
        .width = kFrameWidth,
        .height = kFrameHeight,
        .pix_type = dl::image::DL_IMAGE_PIX_TYPE_RGB888,
    };
    HandDetect *detector = nullptr;
    HandGestureRecognizer *recognizer = nullptr;
    std::list<dl::detect::result_t> trackedHands;
    const char *bestCategory = nullptr;
    float bestScore = 0.0F;
    std::uint32_t bestAt = 0;
    std::size_t classifyRemaining = 0;
    std::uint32_t modelRetryAt = 0,pendingModelLoadMs = 0,lastTimingAt = 0;
    bool modelWarningPrinted = false;
    auto timing = [&](const char *phase,const astra_camera::FrameInfo &info,std::uint32_t inferMs) {
        const std::uint32_t now=millis();
        if(now-lastTimingAt<1000) return;
        lastTimingAt=now;
        Serial.printf("GESTURE_TIMING phase=%s load=%lu fetch=%lu capture_age=%lu rgb=%lu infer=%lu result_age=%lu dropped=%u\n",
            phase,static_cast<unsigned long>(pendingModelLoadMs),static_cast<unsigned long>(info.fetchMs),
            static_cast<unsigned long>(info.captureAgeMs),static_cast<unsigned long>(info.convertMs),
            static_cast<unsigned long>(inferMs),
            static_cast<unsigned long>(info.width && info.height ? now-info.capturedAtMs : UINT32_MAX),info.discardedFrames);
    };

    while (!stopRequested_) {
        if (static_cast<std::int32_t>(millis() - modelRetryAt) < 0) {
            vTaskDelay(pdMS_TO_TICKS(20));
            continue;
        }
        // 先加载模型，再取本阶段的新鲜帧，不让模型初始化消耗图像租约。
        if (detector == nullptr && recognizer == nullptr) {
            const std::size_t largestPsramBlock=heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM);
            if (largestPsramBlock < kModelWorkspaceMinimum) {
                if (!modelWarningPrinted) {
                    ESP_LOGW(kLogTag,"waiting for gesture model memory: largest PSRAM block=%u bytes",
                             static_cast<unsigned>(largestPsramBlock));
                    modelWarningPrinted=true;
                }
                publishObservation(nullptr,0.0F,millis());
                modelRetryAt=millis()+1000;
                continue;
            }
            const std::uint32_t loadAt=millis();
            detector=new (std::nothrow) HandDetect(
                static_cast<HandDetect::model_type_t>(CONFIG_DEFAULT_HAND_DETECT_MODEL),false);
            pendingModelLoadMs=millis()-loadAt;
            if (detector == nullptr || !detector->isReady()) {
                ESP_LOGE(kLogTag,"failed to allocate hand detector");
                delete detector; detector=nullptr;
                publishObservation(nullptr,0.0F,millis());
                modelRetryAt=millis()+1000;
                continue;
            }
            modelWarningPrinted=false;
        }
        if(stopRequested_) break;

        astra_camera::FrameInfo info;
        if (!camera_.copyRgbFrame(rgbBuffer_,kRgbBufferSize,info,pdMS_TO_TICKS(100))) {
            publishObservation(nullptr,0.0F,millis());
            timing("capture_failed",info,0);
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }
        if (info.width != kFrameWidth || info.height != kFrameHeight) {
            publishObservation(nullptr,0.0F,info.capturedAtMs);
            vTaskDelay(pdMS_TO_TICKS(2));
            continue;
        }
        const std::uint32_t frameAt=info.capturedAtMs;

        if (recognizer == nullptr) {
            const std::uint32_t inferAt=millis();
            auto &detections=detector->run(image);
            const std::uint32_t inferMs=millis()-inferAt;
            timing("detect",info,inferMs);
            pendingModelLoadMs=0;
            if (detections.empty()) {
                publishObservation(nullptr,0.0F,frameAt);
                GestureEvent empty;
                empty.timestamp=frameAt;
                xQueueOverwrite(eventQueue_,&empty);
                vTaskDelay(pdMS_TO_TICKS(2));
                continue;
            }
            trackedHands=detections;
            delete detector; detector=nullptr;
            if(stopRequested_) break;
            const std::uint32_t loadAt=millis();
            recognizer=new (std::nothrow) HandGestureRecognizer(HandGestureCls::MOBILENETV2_0_5_S8_V1);
            pendingModelLoadMs=millis()-loadAt;
            if (recognizer == nullptr || !recognizer->isReady()) {
                ESP_LOGE(kLogTag,"failed to allocate hand gesture model");
                delete recognizer; recognizer=nullptr; trackedHands.clear();
                publishObservation(nullptr,0.0F,millis());
                modelRetryAt=millis()+1000;
                continue;
            }
            classifyRemaining=kClassifyBurstFrames;
            bestCategory=nullptr; bestScore=0.0F;
            // 不能沿用检测/模型切换之前的 RGB 帧，下一轮重新抓图再分类。
            continue;
        }

        const std::uint32_t inferAt=millis();
        const std::vector<dl::cls::result_t> results=recognizer->recognize(image,trackedHands);
        const std::uint32_t inferMs=millis()-inferAt;
        const char *frameCategory=nullptr;
        float frameScore=0.0F;
        for (const auto &result : results) {
            if (result.cat_name != nullptr && (frameCategory == nullptr || result.score > frameScore)) {
                frameCategory=result.cat_name; frameScore=result.score;
            }
        }
        // 运动通道逐帧发布；两帧确认不再等待两个完整的检测/加载周期。
        publishObservation(frameCategory,frameScore,frameAt);
        timing("classify",info,inferMs);
        pendingModelLoadMs=0;
        if(frameCategory && (bestCategory == nullptr || frameScore > bestScore)) {
            bestCategory=frameCategory; bestScore=frameScore; bestAt=frameAt;
        }
        if(classifyRemaining>0) --classifyRemaining;
        if(classifyRemaining==0) {
            // 普通菜单/3D 数字仍沿用两帧最佳结果和已有防抖。
            if(bestCategory && eventQueue_) {
                GestureEvent event;
                std::strncpy(event.category,bestCategory,sizeof(event.category)-1);
                event.score=bestScore;
                event.timestamp = bestAt;
                xQueueOverwrite(eventQueue_,&event);
            }
            delete recognizer; recognizer=nullptr; trackedHands.clear();
        }
        vTaskDelay(pdMS_TO_TICKS(1));
    }
    delete recognizer;
    delete detector;
}

void AstraGesture3D::releaseBuffers() {
    if (rgbBuffer_ != nullptr) {
        heap_caps_free(rgbBuffer_);
        rgbBuffer_ = nullptr;
    }
}
