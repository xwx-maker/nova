#pragma once
/* Each capture request layout can be presented more than once. Check only
 * unmodified requests and track the two layouts independently. */
typedef struct {
    u32 tick[2];
    u32 recent;
    u32 seen;
    u32 hold;
} capture_guard_t;

static int gx9_capture_busy(capture_guard_t *guard, u32 layout, u32 now, int held)
{
    u32 mask=1u<<layout;
    if (now-guard->recent>1250u) guard->hold=0;
    if ((guard->seen&mask) && now-guard->tick[layout]<800u) guard->hold=1;
    guard->seen|=mask;
    guard->tick[layout]=now;
    guard->recent=now;
    return guard->hold || held;
}
