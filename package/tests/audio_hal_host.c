/* SPDX-License-Identifier: BSD-2-Clause-Patent */
/* Exercise actual HAL property implementations without opening any audio device. */
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <stdint.h>

static unsigned testCallCounts[4];
static int testCallFailSelector = -1;
static int testHalCall(uint32_t selector) {
    if (selector < 4u) testCallCounts[selector]++;
    return (int)selector == testCallFailSelector ? -1 : 0;
}
#define SHENG_AUDIO_HAL_TEST_CALL testHalCall
#include "../../hal/ShengAudioPlugIn.c"

static unsigned storageReads, storageWrites, notifications;
static int storedMode;
static OSStatus changed(AudioServerPlugInHostRef h, AudioObjectID o, UInt32 n, const AudioObjectPropertyAddress *a) {
    (void)h; (void)o; (void)n; (void)a;
    notifications++;
    return 0;
}
static OSStatus copyStored(AudioServerPlugInHostRef h, CFStringRef key, CFPropertyListRef *out) {
    (void)h;
    assert(CFEqual(key, CFSTR("ShengEffectsMode")));
    storageReads++;
    *out = CFNumberCreate(NULL, kCFNumberIntType, &storedMode);
    return 0;
}
static OSStatus writeStored(AudioServerPlugInHostRef h, CFStringRef key, CFPropertyListRef value) {
    (void)h; (void)key; (void)value;
    storageWrites++;
    return 0;
}
static void assertBypassed(const AudioObjectPropertyAddress *a) {
    CFPropertyListRef out = NULL;
    UInt32 written = 0;
    assert(!GetPropertyData(NULL, kDevice, 0, a, 0, NULL, sizeof out, &written, &out));
    assert(written == sizeof out && out && CFGetTypeID(out) == CFNumberGetTypeID());
    int read = -1;
    assert(CFNumberGetValue((CFNumberRef)out, kCFNumberIntType, &read) && read == 0);
    CFRelease(out);
}

int main(void) {
    AudioServerPlugInHostInterface host = {0};
    host.PropertiesChanged = changed;
    host.CopyFromStorage = copyStored;
    host.WriteToStorage = writeStored;
    AudioObjectPropertyAddress a = {SHENG_AUDIO_EFFECTS_PROPERTY, kAudioObjectPropertyScopeGlobal, 0};
    UInt32 size = 0, written = 0;
    Boolean settable = true;
    assert(HasProperty(NULL, kDevice, 0, &a));
    assert(!IsPropertySettable(NULL, kDevice, 0, &a, &settable) && !settable);
    assert(!GetPropertyDataSize(NULL, kDevice, 0, &a, 0, NULL, &size) && size == sizeof(CFPropertyListRef));
    assertBypassed(&a);
    CFPropertyListRef out = NULL;
    assert(GetPropertyData(NULL, kDevice, 0, &a, 0, NULL, sizeof out - 1, &written, &out) == kAudioHardwareBadPropertySizeError);

    // Pretend the service is already mapped: Initialize must never open a device,
    // restore any legacy stored mode (0..3), or preserve a stale shared mode.
    static uint64_t controlPage[4096 / sizeof(uint64_t)];
    gControl = (ShengAudioControl *)controlPage;
    gControl->volume_gain_q24 = 1u << 23;
    for (storedMode = 0; storedMode <= 3; ++storedMode) {
        gControl->effects_mode = 3;
        assert(!Initialize(NULL, &host));
        assert(storageReads == 0 && storageWrites == 0 && notifications == 0);
        assert(gControl->effects_mode == 0 && gControl->volume_gain_q24 == (1u << 23));
        assertBypassed(&a);
    }
    gControl->effects_mode = 2;
    assertBypassed(&a); // The compatibility getter cannot advertise external nonzero data.
    assert(!connectService() && gControl->effects_mode == 0);

    // Although advertised read-only, direct legacy zero writes are accepted as
    // no-ops. Nonzero modes cannot activate generic effects or claim Dolby success.
    const int modes[] = {0, 1, 2, 3, 4, -1, INT_MAX};
    for (unsigned i = 0; i < sizeof modes / sizeof modes[0]; ++i) {
        CFNumberRef value = CFNumberCreate(NULL, kCFNumberIntType, &modes[i]);
        assert(value);
        const OSStatus expected = modes[i] == 0 ? 0 : kAudioHardwareIllegalOperationError;
        assert(SetPropertyData(NULL, kDevice, 0, &a, 0, NULL, sizeof value, &value) == expected);
        CFRelease(value);
        assert(gControl->effects_mode == 0);
        assertBypassed(&a);
    }
    const double fractions[] = {0.5, -0.5, NAN, INFINITY};
    for (unsigned i = 0; i < sizeof fractions / sizeof fractions[0]; ++i) {
        CFNumberRef value = CFNumberCreate(NULL, kCFNumberDoubleType, &fractions[i]);
        assert(value);
        assert(setProperty(kDevice, &a, sizeof value, &value) == kAudioHardwareIllegalOperationError);
        CFRelease(value);
    }
    int64_t large = INT64_C(1) << 32;
    CFNumberRef value = CFNumberCreate(NULL, kCFNumberSInt64Type, &large);
    assert(value);
    assert(setProperty(kDevice, &a, sizeof value, &value) == kAudioHardwareIllegalOperationError);
    CFRelease(value);
    out = CFSTR("invalid");
    assert(setProperty(kDevice, &a, sizeof out, &out) == kAudioHardwareIllegalOperationError);
    out = kCFBooleanFalse;
    assert(setProperty(kDevice, &a, sizeof out, &out) == kAudioHardwareIllegalOperationError);
    out = NULL;
    assert(setProperty(kDevice, &a, sizeof out, &out) == kAudioHardwareIllegalOperationError);
    assert(setProperty(kDevice, &a, 0, NULL) == kAudioHardwareBadPropertySizeError);
    assert(setProperty(kDevice, &a, sizeof out, NULL) == kAudioHardwareBadPropertySizeError);
    assert(storageReads == 0 && storageWrites == 0 && notifications == 0);
    assert(gControl->effects_mode == 0 && gControl->volume_gain_q24 == (1u << 23));
    assertBypassed(&a);

    a.mSelector = kAudioObjectPropertyCustomPropertyInfoList;
    AudioServerPlugInCustomPropertyInfo custom = {0};
    assert(!propertyData(kDevice, &a, 0, NULL, sizeof custom, &written, &custom));
    assert(written == sizeof custom && custom.mSelector == SHENG_AUDIO_EFFECTS_PROPERTY &&
           custom.mPropertyDataType == kAudioServerPlugInCustomPropertyDataTypeCFPropertyList &&
           custom.mQualifierDataType == kAudioServerPlugInCustomPropertyDataTypeNone);

    // Normal system volume remains writable, with its quiet curve and exact mute.
    a.mSelector = kAudioLevelControlPropertyDecibelRange;
    AudioValueRange range = {0};
    assert(!propertyData(kVolume, &a, 0, NULL, sizeof range, &written, &range));
    assert(range.mMinimum == -72 && range.mMaximum == 0);
    a.mSelector = kAudioLevelControlPropertyScalarValue;
    assert(!IsPropertySettable(NULL, kVolume, 0, &a, &settable) && settable);
    float volume = NAN;
    assert(setProperty(kVolume, &a, sizeof volume, &volume) == kAudioHardwareIllegalOperationError);
    volume = 0;
    assert(!setProperty(kVolume, &a, sizeof volume, &volume) && gain() == 0);
    volume = .0625f;
    assert(!setProperty(kVolume, &a, sizeof volume, &volume));
    assert(fabsf(toDb(atomic_load(&gVolume)) + 40.0f) < .001f);
    assert(fabsf(gain() - powf(10.0f, -40.0f / 20.0f)) < 1e-7f);
    volume = 1;
    assert(!setProperty(kVolume, &a, sizeof volume, &volume) && gain() == 1);
    a.mSelector = kAudioLevelControlPropertyDecibelValue;
    assert(!IsPropertySettable(NULL, kVolume, 0, &a, &settable) && settable);
    volume = -72;
    assert(!setProperty(kVolume, &a, sizeof volume, &volume) && gain() == 0);
    assert(notifications == 4 && storageReads == 0 && storageWrites == 0);
    // Every ordinary key step and quarter step uses the same HAL getters,
    // setters and conversions; none opens an audio device or plays a sample.
    float previousDb = -72;
    const float coarseDb[] = {-72,-40,-35,-30.5f,-26.5f,-22.5f,-19,-16,-13,-10.5f,-8.5f,-6.5f,-5,-3.5f,-2,-1,0};
    for (unsigned step = 0; step <= 64; ++step) {
        const float scalar = step / 64.0f;
        const unsigned lower = step / 4;
        const float expectedDb = step == 64 ? 0 : coarseDb[lower] + (coarseDb[lower+1]-coarseDb[lower])*(step%4)/4;
        a.mSelector = kAudioLevelControlPropertyScalarValue;
        assert(!setProperty(kVolume, &a, sizeof scalar, &scalar));
        a.mSelector = kAudioLevelControlPropertyDecibelValue;
        float db = 0;
        assert(!propertyData(kVolume, &a, 0, NULL, sizeof db, &written, &db));
        assert(fabsf(db - expectedDb) < .0001f && db >= previousDb);
        if (step > 4) assert(db - previousDb <= 1.2501f);
        if (step > 48) assert(db - previousDb <= 0.3751f);
        assert(gain() >= 0.0f && gain() <= 1.0f);
        assert(step ? fabsf(gain() - powf(10, db / 20)) < 1e-6f : gain() == 0);
        a.mSelector = kAudioLevelControlPropertyConvertDecibelsToScalar;
        assert(!propertyData(kVolume, &a, 0, NULL, sizeof db, &written, &db));
        assert(fabsf(db - scalar) < .000001f);
        a.mSelector = kAudioLevelControlPropertyConvertScalarToDecibels;
        assert(!propertyData(kVolume, &a, 0, NULL, sizeof db, &written, &db));
        assert(fabsf(db - expectedDb) < .0001f);
        previousDb = expectedDb;
    }
    // Spot-check key perceptual checkpoints (25%, 50%, 70%, 100%) and over-range clamp (no clipping > 1.0).
    {
        const struct { float scalar; float db; } pts[] = {
            {0.25f, -26.5f}, {0.50f, -13.0f}, {0.70f, -6.2f}, {1.00f, 0.0f}
        };
        for (unsigned i = 0; i < sizeof pts / sizeof pts[0]; ++i) {
            float v = pts[i].scalar;
            a.mSelector = kAudioLevelControlPropertyScalarValue;
            assert(!setProperty(kVolume, &a, sizeof v, &v));
            float db = 0;
            a.mSelector = kAudioLevelControlPropertyDecibelValue;
            assert(!propertyData(kVolume, &a, 0, NULL, sizeof db, &written, &db));
            assert(fabsf(db - pts[i].db) < .0002f);
            assert(fabsf(gain() - powf(10.0f, pts[i].db / 20.0f)) < 1e-5f && gain() <= 1.0f);
            float rt = db;
            a.mSelector = kAudioLevelControlPropertyConvertDecibelsToScalar;
            assert(!propertyData(kVolume, &a, 0, NULL, sizeof rt, &written, &rt));
            assert(fabsf(rt - pts[i].scalar) < .00001f);
        }
        float over = 1.5f;
        a.mSelector = kAudioLevelControlPropertyScalarValue;
        assert(!setProperty(kVolume, &a, sizeof over, &over));
        assert(atomic_load(&gVolume) == 1.0f && gain() == 1.0f);
    }

    // Native output mute control (kMute): class, scope, element, settable boolean, shared gControl mute bit, zero gain while preserving gVolume.
    {
        AudioObjectID objs[8] = {0};
        AudioObjectPropertyAddress ca = {kAudioObjectPropertyControlList, kAudioObjectPropertyScopeOutput, kAudioObjectPropertyElementMain};
        assert(!propertyData(kDevice, &ca, 0, NULL, sizeof objs, &written, objs));
        assert(written == 2 * sizeof(AudioObjectID) && objs[0] == kVolume && objs[1] == kMute);
        ca.mScope = kAudioObjectPropertyScopeGlobal;
        assert(!propertyData(kDevice, &ca, 0, NULL, sizeof objs, &written, objs));
        assert(written == 3 * sizeof(AudioObjectID) && objs[0] == kVolume && objs[1] == kMute && objs[2] == kInVolume);
        ca.mSelector = kAudioObjectPropertyOwnedObjects;
        assert(!propertyData(kDevice, &ca, 0, NULL, sizeof objs, &written, objs));
        assert(written == 5 * sizeof(AudioObjectID));

        AudioObjectPropertyAddress ma = {kAudioObjectPropertyClass, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain};
        AudioClassID cid = 0;
        assert(!propertyData(kMute, &ma, 0, NULL, sizeof cid, &written, &cid) && cid == kAudioMuteControlClassID);
        ma.mSelector = kAudioObjectPropertyBaseClass;
        assert(!propertyData(kMute, &ma, 0, NULL, sizeof cid, &written, &cid) && cid == kAudioBooleanControlClassID);
        ma.mSelector = kAudioControlPropertyScope;
        AudioObjectPropertyScope sc = 0;
        assert(!propertyData(kMute, &ma, 0, NULL, sizeof sc, &written, &sc) && sc == kAudioObjectPropertyScopeOutput);
        ma.mSelector = kAudioControlPropertyElement;
        AudioObjectPropertyElement el = 99;
        assert(!propertyData(kMute, &ma, 0, NULL, sizeof el, &written, &el) && el == kAudioObjectPropertyElementMain);
        ma.mSelector = kAudioObjectPropertyCustomPropertyInfoList;
        assert(!propertyData(kMute, &ma, 0, NULL, sizeof objs, &written, objs) && written == 0);

        ma.mSelector = kAudioBooleanControlPropertyValue;
        settable = false;
        assert(HasProperty(NULL, kMute, 0, &ma));
        assert(!IsPropertySettable(NULL, kMute, 0, &ma, &settable) && settable);
        UInt32 mv = 99;
        assert(!propertyData(kMute, &ma, 0, NULL, sizeof mv, &written, &mv) && written == sizeof mv && mv == 0);
        assert(!(gControl->state & kShengAudioOutputMuted));
        assert(gain() == 1.0f);

        const unsigned notifBefore = notifications;
        mv = 1;
        assert(!SetPropertyData(NULL, kMute, 0, &ma, 0, NULL, sizeof mv, &mv));
        assert(notifications == notifBefore + 1);
        assert((gControl->state & kShengAudioOutputMuted) != 0u);
        assert(gain() == 0.0f && atomic_load(&gVolume) == 1.0f);
        assert(!propertyData(kMute, &ma, 0, NULL, sizeof mv, &written, &mv) && mv == 1);

        // Idempotent mute write emits no duplicate notification.
        mv = 2;
        assert(!SetPropertyData(NULL, kMute, 0, &ma, 0, NULL, sizeof mv, &mv));
        assert(notifications == notifBefore + 1 && (gControl->state & kShengAudioOutputMuted));

        // Unmute restores gain cleanly without altering volume slider.
        mv = 0;
        assert(!SetPropertyData(NULL, kMute, 0, &ma, 0, NULL, sizeof mv, &mv));
        assert(notifications == notifBefore + 2);
        assert(!(gControl->state & kShengAudioOutputMuted));
        assert(gain() == 1.0f);
        assert(SetPropertyData(NULL, kMute, 0, &ma, 0, NULL, sizeof(UInt32) - 1, &mv) == kAudioHardwareBadPropertySizeError);
    }

    // 按需麦克风采集测试：仅播放（StartIO + WriteMix）不得拉起 ShengAudioStartInput；
    // 只有真正发生 ReadInput 时才启动采集，静默超时 1.5s 或 StopIO 后自动关闭。
    {
        static int16_t dummyOut[SHENG_AUDIO_RING_FRAMES * 2];
        static int16_t dummyIn[SHENG_AUDIO_RING_FRAMES];
        gOut = dummyOut;
        gIn = dummyIn;
        gHostTicksPerFrame = 500.0; // 24 MHz / 48 kHz
        gControl->out_anchor_host = 0;
        gControl->state = ShengAudioOutputReady | ShengAudioInputReady;
        memset(testCallCounts, 0, sizeof testCallCounts);
        testCallFailSelector = -1;

        assert(!StartIO(NULL, kDevice, 1));
        assert(gIoUsers == 1);
        assert(testCallCounts[ShengAudioStartOutput] == 1);
        assert(testCallCounts[ShengAudioStartInput] == 0);
        assert(!gInputRunning && atomic_load(&gInputWanted) == 0u);

        // 仅播视频（WriteMix）不会触发麦克风采集。
        Float32 mixBuf[64] = {0};
        AudioServerPlugInIOCycleInfo ioInfo = {0};
        ioInfo.mOutputTime.mSampleTime = 480;
        assert(!DoIOOperation(NULL, kDevice, kOutStream, 1, kAudioServerPlugInIOOperationWriteMix, 32, &ioInfo, mixBuf, NULL));
        pthread_mutex_lock(&gLock);
        micApplyStartLocked();
        pthread_mutex_unlock(&gLock);
        assert(testCallCounts[ShengAudioStartInput] == 0 && !gInputRunning);

        // 停止仅播放会话时也不应多余调用 ShengAudioStopInput。
        assert(!StopIO(NULL, kDevice, 1));
        assert(gIoUsers == 0);
        assert(testCallCounts[ShengAudioStopOutput] == 1);
        assert(testCallCounts[ShengAudioStopInput] == 0);

        // 新会话中真正发生 ReadInput 时，通过真实 GCD 队列按需异步启动麦克风采集。
        assert(!StartIO(NULL, kDevice, 2));
        Float32 inBuf[32] = {0};
        ioInfo.mInputTime.mSampleTime = 480;
        const uint64_t t0 = 100000000ULL;
        micRequestFromIO(t0);
        dispatch_sync(gMicQueue, ^{});
        pthread_mutex_lock(&gLock);
        assert(testCallCounts[ShengAudioStartInput] == 1 && gInputRunning);
        // 运行期间再次 ReadInput 不重复调用 StartInput。
        micRequestFromIO(t0 + 1000000ULL);
        pthread_mutex_unlock(&gLock);
        dispatch_sync(gMicQueue, ^{});
        pthread_mutex_lock(&gLock);
        assert(testCallCounts[ShengAudioStartInput] == 1 && gInputRunning);
        // 未到 1.5s 超时不应停止。
        micCheckIdleLocked(t0 + 1000000ULL + micIdleTimeoutTicks() - 1ULL);
        assert(testCallCounts[ShengAudioStopInput] == 0 && gInputRunning);
        // 超过 1.5s 无 ReadInput 自动停止并复位，支持后续再次按需启动。
        micCheckIdleLocked(t0 + 1000000ULL + micIdleTimeoutTicks());
        assert(testCallCounts[ShengAudioStopInput] == 1 && !gInputRunning && atomic_load(&gInputWanted) == 0u);
        pthread_mutex_unlock(&gLock);

        // 再次真正通过 DoIOOperation(ReadInput) 触发二次启动，并在 StopIO 时一并停止。
        assert(!DoIOOperation(NULL, kDevice, kInStream, 2, kAudioServerPlugInIOOperationReadInput, 32, &ioInfo, inBuf, NULL));
        dispatch_sync(gMicQueue, ^{});
        pthread_mutex_lock(&gLock);
        assert(testCallCounts[ShengAudioStartInput] == 2 && gInputRunning);
        pthread_mutex_unlock(&gLock);
        assert(!StopIO(NULL, kDevice, 2));
        assert(testCallCounts[ShengAudioStopInput] == 2 && !gInputRunning && atomic_load(&gInputWanted) == 0u);

        // StartInput 失败时复位 gInputWanted 允许下次重试。
        assert(!StartIO(NULL, kDevice, 3));
        testCallFailSelector = ShengAudioStartInput;
        micRequestFromIO(t0);
        dispatch_sync(gMicQueue, ^{});
        pthread_mutex_lock(&gLock);
        assert(!gInputRunning && atomic_load(&gInputWanted) == 0u);
        pthread_mutex_unlock(&gLock);
        testCallFailSelector = -1;
        assert(!StopIO(NULL, kDevice, 3));
        dispatch_sync(gMicQueue, ^{});
    }
    puts("PASS actual HAL retired xseq read-only CFNumber 0, zero-write compatibility, nonzero/malformed rejection, stored modes 0..3 ignored without storage/notifications, -72 dB system volume, native mute control, demand-driven mic input and exact mute; no device opened");
}
