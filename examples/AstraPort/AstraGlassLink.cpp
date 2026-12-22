#include "AstraGlassLink.h"
#include <Arduino.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <esp_heap_caps.h>

esp_err_t AstraGlassLink::open() {
    if(!observations_) observations_=xQueueCreate(1,sizeof(Observation));
    if(!observations_) return ESP_ERR_NO_MEM;
    if(!worker_ && xTaskCreate(taskEntry,"glass_link",6144,this,3,&worker_)!=pdPASS) return ESP_ERR_NO_MEM;
    heartbeat();
    __atomic_store_n(&busy_,true,__ATOMIC_RELEASE);
    __atomic_store_n(&wanted_,true,__ATOMIC_RELEASE);
    post(1); return ESP_OK;
}
void AstraGlassLink::close() {
    __atomic_store_n(&wanted_,false,__ATOMIC_RELEASE); stop(); post(2);
}
void AstraGlassLink::stop() { post(16); }
void AstraGlassLink::heartbeat() { __atomic_store_n(&uiAt_,millis(),__ATOMIC_RELEASE); }
void AstraGlassLink::observe(uint8_t digit,uint32_t at) {
    if(observations_) { Observation event{digit,at}; xQueueOverwrite(observations_,&event); }
}
AstraGlassLinkView AstraGlassLink::snapshot() {
    portENTER_CRITICAL(&mux_); auto copy=view_; portEXIT_CRITICAL(&mux_); return copy;
}
void AstraGlassLink::taskEntry(void *context) { static_cast<AstraGlassLink*>(context)->run(); }
void AstraGlassLink::run() {
    bool initialized=false,active=false,closing=false,enabled=false,spinPending=false,spinning=false;
    uint32_t retryAt=0,spinAt=0,spinSent=0,epoch=0;
    bool wasDriving=false;
    uint32_t lastDiagnostic=0,lastObservationAt=0,lastObservationAge=UINT32_MAX;
    uint8_t lastObservationDigit=0;
    bool observationSeen=false;
    AstraGlassGesture input;
    esp_err_t error=ESP_OK;
    TickType_t wake=xTaskGetTickCount();
    for(;;) {
        const uint32_t now=millis();
        const uint32_t commands=__atomic_exchange_n(&commands_,0,__ATOMIC_ACQ_REL);
        const bool wanted=__atomic_load_n(&wanted_,__ATOMIC_ACQUIRE);
        const bool uiStale=active && (enabled || spinPending || spinning) &&
            now-__atomic_load_n(&uiAt_,__ATOMIC_ACQUIRE)>250;
        if(uiStale) __atomic_store_n(&wanted_,false,__ATOMIC_RELEASE);
        if(commands&1) { enabled=false; input.reset(); retryAt=0; xQueueReset(observations_); }
        if(commands&(2|16|32) || uiStale) {
            enabled=false; input.cancel(); spinPending=spinning=false; wasDriving=false;
            xQueueReset(observations_);
            if(initialized) { endpoint_.drive(false,false,false,0,0); endpoint_.stop(); }
        }
        if((commands&2) || (active && !wanted) || uiStale) {
            if(initialized) { endpoint_.close(); endpoint_.poll(); }
            active=false; closing=true;
        }
        if(wanted && !active && !closing && int32_t(now-retryAt)>=0) {
            __atomic_store_n(&busy_,true,__ATOMIC_RELEASE);
            // Wi-Fi 模式和扫描由 AstraGlassServices 管理，此任务只拥有 ESP-NOW。
            error=initialized ? endpoint_.resumeRadio() : endpoint_.begin(false,petlink::Callbacks(),petlink::Profile::Glass);
            if(error==ESP_OK) { initialized=true; active=true; endpoint_.open(); }
            else retryAt=now+3000;
        }
        petlink::Snapshot state;
        if(initialized) {
            if(active) {
                if(commands&4) endpoint_.pair();
                if(commands&8) endpoint_.confirm();
                if(commands&32) endpoint_.forget();
            }
            state=endpoint_.snapshot();
            if((commands&64) && active && state.connected && !state.fault) {
                enabled=true; input.reset(); xQueueReset(observations_); epoch=state.sceneEpoch;
            }
            const bool epochStopped=wasDriving && state.sceneEpoch!=epoch;
            if(!state.connected || state.fault || epochStopped ||
                (wasDriving && state.phase!=petlink::Phase::Driving)) {
                if(enabled && (wasDriving || spinning || spinPending)) endpoint_.stop();
                enabled=false; spinPending=spinning=false; input.cancel(); wasDriving=false;
            }
            Observation observation;
            while(xQueueReceive(observations_,&observation,0)==pdTRUE) {
                lastObservationAt=observation.at;
                lastObservationAge=now-observation.at;
                lastObservationDigit=observation.digit;
                observationSeen=true;
                if(enabled) input.observe(observation.digit,observation.at,now);
            }
            uint8_t direction=enabled ? input.movement(now) : 0;
            if(enabled && !spinPending && !spinning && state.connected && !state.locked && state.sceneEpoch && input.takeSpin(now)) {
                endpoint_.drive(false,true,true,0,0); endpoint_.stop();
                spinPending=true; spinning=false; spinAt=now; spinSent=0; wasDriving=false;
            }
            if(direction && (spinPending || spinning)) {
                endpoint_.stop(); spinPending=spinning=false; wasDriving=false;
            }
            if(spinPending && !state.locked && state.sceneEpoch && state.phase!=petlink::Phase::Driving) {
                if(!spinSent && now-spinAt>=150) {
                    endpoint_.event(7); spinSent=now;
                    Serial.println("GLASS_SPIN request event=7");
                }
                if(spinSent && state.event==7 && state.eventResult==1) {
                    Serial.printf("GLASS_SPIN accepted id=%lu\n",static_cast<unsigned long>(state.eventId));
                    spinPending=false; spinning=true; spinAt=now;
                }
            }
            if(spinPending && now-spinAt>1200) {
                Serial.printf("GLASS_SPIN timeout event=%u result=%u locked=%u\n",
                              unsigned(state.event),unsigned(state.eventResult),unsigned(state.locked));
                endpoint_.stop(); spinPending=false;
            }
            if(spinning && now-spinAt>=3250) { endpoint_.stop(); spinning=false; input.cancel(); }
            const bool drive=active && enabled && direction && !spinPending && !spinning && !state.locked && !state.fault && state.sceneEpoch;
            int16_t linear=direction==1 ? 350 : direction==2 ? -300 : 0;
            int16_t angular=direction==3 ? 350 : direction==4 ? -350 : 0;
            // fresh 来自观察帧租约，不来自 worker 心跳；首帧由 Endpoint 强制置零。
            endpoint_.drive(drive,drive,true,drive ? linear : 0,drive ? angular : 0);
            endpoint_.poll(); state=endpoint_.snapshot();
            if(drive && state.phase==petlink::Phase::Driving) { wasDriving=true; epoch=state.sceneEpoch; }
            if(!direction && wasDriving) { wasDriving=false; }
        }
        if(closing && (!initialized || endpoint_.radioIdle())) {
            closing=false;
            if(!__atomic_load_n(&wanted_,__ATOMIC_ACQUIRE))
                __atomic_store_n(&busy_,false,__ATOMIC_RELEASE);
        }
        AstraGlassLinkView next;
        next.link=state; next.error=error; next.enabled=enabled; next.spinning=spinning || spinPending;
        next.gesture=next.spinning ? 5 : enabled ? input.movement(now) : 0;
        portENTER_CRITICAL(&mux_); view_=next; portEXIT_CRITICAL(&mux_);
        // 每秒一次分层诊断，区分识别、控制启用、链路和车端 ACK；不续租旧输入。
        if((active || closing || wanted) && now-lastDiagnostic>=1000) {
            lastDiagnostic=now;
            const char *gate=!state.connected ? "not_connected" : state.fault ? "car_unavailable" :
                !enabled ? "not_enabled" : state.locked ? "waiting_release" :
                !observationSeen ? "no_observation" :
                (lastObservationAge>=AstraGlassGesture::kLeaseMs || input.observationAge(now)>=AstraGlassGesture::kLeaseMs) ? "stale_frame" :
                input.confirmations()<2 ? "confirming" : "ready";
            Serial.printf("GLASS_LINK active=%u bound=%u connected=%u enabled=%u fault=%u locked=%u hs=%u stop=%u err=%ld gate=%s\n",
                          unsigned(active),unsigned(state.bound),unsigned(state.connected),unsigned(enabled),
                          unsigned(state.fault),unsigned(state.locked),unsigned(state.handshake),unsigned(state.reason),long(error),gate);
            Serial.printf("GLASS_INPUT obs=%u recv_age=%lu age=%lu candidate=%u count=%u pending=%u spin=%u event=%u id=%lu result=%u\n",
                          unsigned(lastObservationDigit),static_cast<unsigned long>(lastObservationAge),
                          static_cast<unsigned long>(observationSeen ? now-lastObservationAt : UINT32_MAX),
                          unsigned(input.candidate()),unsigned(input.confirmations()),unsigned(spinPending),unsigned(spinning),
                          unsigned(state.event),static_cast<unsigned long>(state.eventId),unsigned(state.eventResult));
        }
        if(xTaskGetTickCount()-wake>pdMS_TO_TICKS(100)) wake=xTaskGetTickCount();
        vTaskDelayUntil(&wake,pdMS_TO_TICKS(10));
    }
}
