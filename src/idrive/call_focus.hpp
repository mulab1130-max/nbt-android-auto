#ifndef NBT_CALL_FOCUS_HPP
#define NBT_CALL_FOCUS_HPP

// Called only for a BMW call that began over projection. All times in ms.
namespace callfocus {
enum Action { Wait, Cancel, Direct, Menu, Restore };
inline Action decide(bool running, bool driverLeft, bool parking, bool focused,
                     bool pending, bool due, bool directAllowed, long long lostFor,
                     long long sinceMenu, long long sinceDirect) {
    if (!running || driverLeft || parking) return Cancel;
    if (focused) return Wait;
    if (pending) return due ? Restore : Wait;
    if (directAllowed && sinceMenu >= 1500) return Direct;
    if (lostFor >= 1000 && sinceMenu >= 1500 && sinceDirect >= 1000) return Menu;
    return Wait;
}
}
#endif
