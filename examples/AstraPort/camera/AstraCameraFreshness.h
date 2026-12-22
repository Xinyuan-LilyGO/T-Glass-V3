#pragma once
#include <stdint.h>

namespace astra_camera {
constexpr uint32_t kMaximumCaptureAgeMs=150;
constexpr unsigned kFreshFrameAttempts=3;

constexpr bool freshCapture(uint32_t capturedAt,uint32_t now) {
    return now-capturedAt<=kMaximumCaptureAgeMs;
}

/* 旧帧由本函数归还；成功返回的新帧归调用者所有。限制次数，禁止无限排空。 */
template<class Grab,class Release,class Clock,class Timestamp>
constexpr auto takeFreshFrame(Grab grab,Release release,Clock clock,Timestamp timestamp,unsigned &discarded,uint32_t &captureAge)
    -> decltype(grab()) {
    discarded=0; captureAge=0;
    for(unsigned attempt=0;attempt<kFreshFrameAttempts;++attempt) {
        auto *frame=grab();
        if(!frame) return nullptr;
        const uint32_t captured=timestamp(frame),now=clock();
        captureAge=now-captured;
        if(freshCapture(captured,now)) return frame;
        release(frame);
        ++discarded;
    }
    return nullptr;
}
} // namespace astra_camera
