# Controller and screen selection

[Function index](README.md)

At boot, main configures the controller and picks a screen. On each update the UI
can switch screens by storing a different enum. See [the main
loop](../003-now-playing.md#main) for the order of these calls.

## `src/lib/init_subsystems/init_sampling_analog.c`

### [`init_sampling_analog`](../../src/lib/init_subsystems/init_sampling_analog.c#L14)

The zero passed to sceCtrlSetSamplingCycle selects the default interval. Enabling
analog sampling also leaves the digital buttons available to the main loop.

<details>
<summary>Read the full function</summary>

```c
void init_sampling_analog(void) {
	/* Use the SDK default sampling cycle. */
	sceCtrlSetSamplingCycle(0);

	/* Enable analog stick data while keeping normal button reads available. */
	sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);
}
```

</details>

## `src/state/app_state.c`

### [`setActiveScreen`](../../src/state/app_state.c#L18)

Changing the enum lets a button handler request a transition. The next dispatch in
main reads the new value, so screens do not have to call one another's render
functions.

<details>
<summary>Read the full function</summary>

```c
void setActiveScreen(ActiveScreen currentScreen) {
	/* Replace the file-local active screen value. */
	currentActiveScreen = currentScreen;
}
```

</details>

### [`getActiveScreen`](../../src/state/app_state.c#L27)

Returning the enum by value gives the caller a snapshot. A local copy stays
unchanged even if the next button switches screens.

<details>
<summary>Read the full function</summary>

```c
ActiveScreen getActiveScreen(void) {
	/* Return an enum copy. Later screen changes cannot alter that copy. */
	return currentActiveScreen;
}
```

</details>
