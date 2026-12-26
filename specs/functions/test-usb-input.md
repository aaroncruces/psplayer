# Testing the button sender

[Function index](README.md)

The tests replace the socket with a simulated endpoint. The [USB
wrappers](../001-development-tools/usb-input-review.md) document the other end of
the exchange.

## `tests/test_usb_input.py`

### [`tap`](../../tests/test_usb_input.py#L21)

Run the VS Code task arguments through a simulated socket. The reply is controlled
by the test so a failed receipt can be checked without touching USB.

<details>
<summary>Read the full function</summary>

```python
    def tap(self, button, reply, status):
        args = [arg.replace("${workspaceFolder}", str(ROOT)).replace("${input:pspButton}", button)
                for arg in TASK["args"]]
        with patch("socket.create_connection") as connect, patch.object(sys, "argv", args):
            client = connect.return_value.__enter__.return_value
            if isinstance(reply, Exception):
                client.recv.side_effect = reply
            else:
                client.recv.return_value = reply
            with contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()):
                with self.assertRaises(SystemExit) as result:
                    runpy.run_path(args[0], run_name="__main__")
            self.assertEqual(result.exception.code, status)
            connect.assert_called_once_with(("127.0.0.1", 10005), timeout=2)
            client.recv.assert_called_once_with(1)
            return client.sendall.call_args.args[0]
```

</details>

### [`test_all_button_codes`](../../tests/test_usb_input.py#L40)

Check every picker label against its PSP button bit. A tap and its receipt share
the low four bits identifying that button.

<details>
<summary>Read the full function</summary>

```python
    def test_all_button_codes(self):
        indices = dict(select=0, start=3, up=4, right=5, down=6, left=7, l=8, r=9,
                       triangle=12, circle=13, cross=14, square=15)
        self.assertCountEqual(BUTTONS, indices)
        for button, index in indices.items():
            with self.subTest(button=button):
                self.assertEqual(self.tap(button, bytes([0xb0 | index]), 0), bytes([0xa0 | index]))
```

</details>

### [`test_closed_echo_wrong_button_and_timeout`](../../tests/test_usb_input.py#L50)

Simulate a disconnect, an echoed command, a receipt for another button and a
timeout. None confirms that the requested tap was applied.

<details>
<summary>Read the full function</summary>

```python
    def test_closed_echo_wrong_button_and_timeout(self):
        for reply in (b"", b"\xae", b"\xbd", TimeoutError()):
            with self.subTest(reply=reply):
                self.tap("cross", reply, 1)
```

</details>
