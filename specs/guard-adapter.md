# Connecting the switch guard on a card launch

A brief push into POWER can happen as the PSP leaves HOLD. The player
must be able to start even on a system without the [guard](hold-guard.md).
This small user module imports the guard only after it starts. It stays
in memory until the player withdraws the call at exit. PSPLink can
provide that same import before launching the listening player.

### [`module_start`](../src/modules/system/guard.c#L27)

The standalone player has slots for the power and sound calls. A copied startup message points to that pair. Only after the loader succeeds can the power callback borrow the user call.

```c
int module_start(SceSize args, void *argp) {
    /* One star points to the pair. The next points to its copied address. */
    GuardCalls **message = argp;
    /* Never follow a missing address or a truncated message. */
    if (args != sizeof(*message) || !message || !*message) return 1;
    (*message)->power = psplayer_guard_switch;
    (*message)->sound = psplayer_guard_sound;
    /* Main needs these addresses until its last input and power calls. */
    return 0;
}
```

### [`module_stop`](../src/modules/system/guard.c#L47)

The card launcher gives this adapter back first. The kernel service answering its calls must remain loaded until then.

```c
int module_stop(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    /* Only the kernel service has an event handler to unregister. */
    return 0;
}
```
