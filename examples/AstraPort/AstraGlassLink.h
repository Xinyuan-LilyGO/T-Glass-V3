#pragma once
#include <stdint.h>
#include <PetLink.h>
#include <freertos/task.h>
#include <freertos/queue.h>
#include "AstraGlassGesture.h"

struct AstraGlassLinkView {
    petlink::Snapshot link;
    esp_err_t error=ESP_OK;
    bool enabled=false,spinning=false;
    uint8_t gesture=0;
};
/* 唯一持久 worker；无线操作不从菜单回调执行，UI 只交换命令和快照。 */
class AstraGlassLink {
public:
    esp_err_t open();
    void close();
    void pair() { post(4); }
    void confirm() { post(8); }
    void stop();
    void enable() { post(64); }
    void forget() { stop(); post(32); }
    void observe(uint8_t digit,uint32_t at);
    void heartbeat();
    bool busy() const { return __atomic_load_n(&busy_,__ATOMIC_ACQUIRE); }
    AstraGlassLinkView snapshot();
private:
    struct Observation { uint8_t digit; uint32_t at; };
    void post(uint32_t command) { __atomic_fetch_or(&commands_,command,__ATOMIC_RELEASE); }
    static void taskEntry(void *context);
    void run();
    petlink::Endpoint endpoint_;
    TaskHandle_t worker_=nullptr;
    QueueHandle_t observations_=nullptr;
    uint32_t commands_=0,uiAt_=0;
    bool wanted_=false,busy_=false;
    portMUX_TYPE mux_=portMUX_INITIALIZER_UNLOCKED;
    AstraGlassLinkView view_;
};
