#include "jog.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void StartPulse(C620Jog *jog, uint32_t start)
{
    assert(!C620Jog_Step(jog, start, false, true, 0));
    assert(!C620Jog_Step(jog, start + 60, false, true, 0));
    assert(!C620Jog_Step(jog, start + 61, true, true, 0));
    assert(!C620Jog_Step(jog, start + 90, true, true, 0));
    assert(C620Jog_Step(jog, start + 91, true, true, 0));
}

static void TestHoldAtBootAndPressBounce(void)
{
    C620Jog jog = {0};
    assert(!C620Jog_Step(&jog, 0, true, false, 0));
    assert(!C620Jog_Step(&jog, 10, true, true, 0));
    assert(!C620Jog_Step(&jog, 500, true, true, 0));
    assert(!C620Jog_Step(&jog, 501, false, true, 0));
    assert(!C620Jog_Step(&jog, 560, true, true, 0));
    assert(!C620Jog_Step(&jog, 900, true, true, 0));

    assert(!C620Jog_Step(&jog, 901, false, true, 0));
    assert(!C620Jog_Step(&jog, 961, false, true, 0));
    assert(!C620Jog_Step(&jog, 962, true, true, 0));
    assert(!C620Jog_Step(&jog, 965, false, true, 0));
    assert(!C620Jog_Step(&jog, 966, true, true, 0));
    assert(!C620Jog_Step(&jog, 995, true, true, 0));
    assert(C620Jog_Step(&jog, 996, true, true, 0));
}

static void TestPulseEndsAcrossTickWrapAndDoesNotRepeat(void)
{
    C620Jog jog = {0};
    const uint32_t start = UINT32_MAX - 100;
    StartPulse(&jog, start);
    assert(C620Jog_Step(&jog, start + 210, true, true, 180));
    assert(!C620Jog_Step(&jog, start + 211, true, true, 180));
    assert(!C620Jog_Step(&jog, start + 2000, true, true, 0));
    StartPulse(&jog, start + 2001);
}

static void TestReleaseOrFaultRequiresAnotherPress(void)
{
    C620Jog jog = {0};
    StartPulse(&jog, 0);
    assert(!C620Jog_Step(&jog, 92, false, true, 0));
    assert(!C620Jog_Step(&jog, 93, true, true, 0));
    assert(!C620Jog_Step(&jog, 300, true, true, 0));

    StartPulse(&jog, 301);
    assert(!C620Jog_Step(&jog, 393, true, false, 0));
    assert(!C620Jog_Step(&jog, 394, true, true, 0));
    assert(!C620Jog_Step(&jog, 700, true, true, 0));
}

static void TestRejectMovingStartAndStopOverspeed(void)
{
    C620Jog jog = {0};
    assert(!C620Jog_Step(&jog, 0, false, true, 0));
    assert(!C620Jog_Step(&jog, 60, false, true, 0));
    assert(!C620Jog_Step(&jog, 61, true, true, 101));
    assert(!C620Jog_Step(&jog, 200, true, true, 0));

    StartPulse(&jog, 201);
    assert(C620Jog_Step(&jog, 293, true, true, -299));
    assert(!C620Jog_Step(&jog, 294, true, true, -300));
    assert(!C620Jog_Step(&jog, 295, true, true, 0));
}

static void TestSelectOnlyOneKnownId(void)
{
    assert(C620Jog_SelectId(0, 0) == 0);
    assert(C620Jog_SelectId(1, 1) == 1);
    assert(C620Jog_SelectId(2, 2) == 2);
    assert(C620Jog_SelectId(4, 4) == 3);
    assert(C620Jog_SelectId(8, 8) == 4);
    assert(C620Jog_SelectId(0xF, 0xF) == 0);
    assert(C620Jog_SelectId(0x9, 0x8) == 0);
    assert(C620Jog_SelectId(0x4, 0) == 0);
    assert(C620Jog_SelectId(0x10, 0x10) == 0);
}

static void TestFrameDrivesOnlySelectedId(void)
{
    const uint8_t drives[4][8] = {
        {0x01, 0x90, 0, 0, 0, 0, 0, 0},
        {0, 0, 0x01, 0x90, 0, 0, 0, 0},
        {0, 0, 0, 0, 0x01, 0x90, 0, 0},
        {0, 0, 0, 0, 0, 0, 0x01, 0x90},
    };
    uint8_t data[8];
    const uint8_t stop[8] = {0};
    for (uint8_t id = 1; id <= 4; ++id) {
        C620Jog_Encode(id, true, data);
        assert(memcmp(data, drives[id - 1], sizeof(data)) == 0);
        C620Jog_Encode(id, false, data);
        assert(memcmp(data, stop, sizeof(data)) == 0);
    }
    C620Jog_Encode(0, true, data);
    assert(memcmp(data, stop, sizeof(data)) == 0);
    C620Jog_Encode(5, true, data);
    assert(memcmp(data, stop, sizeof(data)) == 0);
}

int main(void)
{
    TestHoldAtBootAndPressBounce();
    TestPulseEndsAcrossTickWrapAndDoesNotRepeat();
    TestReleaseOrFaultRequiresAnotherPress();
    TestRejectMovingStartAndStopOverspeed();
    TestSelectOnlyOneKnownId();
    TestFrameDrivesOnlySelectedId();
    puts("C620 jog tests passed");
    return 0;
}
