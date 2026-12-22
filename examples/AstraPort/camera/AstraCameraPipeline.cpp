#include "AstraCameraPipeline.h"

#include <esp_camera.h>
#include <img_converters.h>
#include <esp_timer.h>
#include "AstraCameraFreshness.h"

namespace {
std::uint32_t cameraClockMs() { return static_cast<std::uint32_t>(esp_timer_get_time()/1000); }
std::uint32_t captureTimeMs(const camera_fb_t *frame) {
    return static_cast<std::uint32_t>(static_cast<std::uint64_t>(frame->timestamp.tv_sec)*1000U+
                                      frame->timestamp.tv_usec/1000U);
}
} // namespace

AstraCameraPipeline::AstraCameraPipeline(bool cameraReady)
    : cameraReady_(cameraReady),
      mutex_(xSemaphoreCreateMutex()) {
    if (mutex_ == nullptr) {
        cameraReady_ = false;
    }
}

AstraCameraPipeline::~AstraCameraPipeline() {
    if (mutex_ != nullptr) {
        vSemaphoreDelete(mutex_);
        mutex_ = nullptr;
    }
}

bool AstraCameraPipeline::available() const {
    return cameraReady_ && mutex_ != nullptr;
}

bool AstraCameraPipeline::copyJpegFrame(std::uint8_t *destination,
                                         std::size_t capacity,
                                         astra_camera::FrameInfo &info,
                                         TickType_t timeout) {
    if (!available() || destination == nullptr || capacity == 0) {
        return false;
    }
    if (xSemaphoreTake(mutex_, timeout) != pdTRUE) {
        return false;
    }

    camera_fb_t *frame = esp_camera_fb_get();
    bool copied = false;
    if (frame != nullptr) {
        copied = astra_camera::copyJpegBytes(destination,
                                              capacity,
                                              frame->buf,
                                              frame->len,
                                              frame->width,
                                              frame->height,
                                              info,
                                              frame->format == PIXFORMAT_JPEG);
        if(copied) info.capturedAtMs=static_cast<std::uint32_t>(
            static_cast<std::uint64_t>(frame->timestamp.tv_sec)*1000U+
            frame->timestamp.tv_usec/1000U);
        esp_camera_fb_return(frame);
    }

    xSemaphoreGive(mutex_);
    return copied;
}

bool AstraCameraPipeline::copyRgbFrame(std::uint8_t *destination,
                                      std::size_t capacity,
                                      astra_camera::FrameInfo &info,
                                      TickType_t timeout) {
    info={};
    if(!available() || !destination || !capacity ||
       xSemaphoreTake(mutex_,timeout)!=pdTRUE) return false;
    const std::uint32_t fetchStarted=cameraClockMs();
    camera_fb_t *frame=astra_camera::takeFreshFrame(
        []() { return esp_camera_fb_get(); },
        [](camera_fb_t *old) { esp_camera_fb_return(old); },
        cameraClockMs,captureTimeMs,info.discardedFrames,info.captureAgeMs);
    const std::uint32_t convertStarted=cameraClockMs();
    info.fetchMs=convertStarted-fetchStarted;
    bool copied=false;
    if(frame) {
        info.capturedAtMs=captureTimeMs(frame);
        info.captureAgeMs=convertStarted-info.capturedAtMs;
        const std::size_t required=static_cast<std::size_t>(frame->width)*frame->height*3U;
        if(frame->width && frame->height && required<=capacity &&
           fmt2rgb888(frame->buf,frame->len,frame->format,destination)) {
            info.width=frame->width; info.height=frame->height; info.length=required;
            copied=true;
        }
        esp_camera_fb_return(frame);
    }
    info.convertMs=cameraClockMs()-convertStarted;
    xSemaphoreGive(mutex_);
    return copied;
}
