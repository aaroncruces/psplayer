# Build test helpers

[Function index](README.md)

The [test script](../../tests/check-build.py) runs its checks at file scope in a
temporary checkout. These two functions capture the build log and the files
produced. The test also checks that every label has both translations,
fits its allotted font cells and is identical in the development and
installed packages. For example, ñ takes two bytes in the INI and only
one cell when drawing Español. The file-level checks also compare the
release POWER guard with the PSPLink binary and verify that the
installed adapter imports the matching service. The package checks
include the v0.3 Game menu title, all 19 PRXs, the FDK and FAAD2 notices and both source archives in each tree.

## `tests/check-build.py`

### [`make`](../../tests/check-build.py#L14)

Run the PSP build wrapper in the disposable checkout. Merging diagnostics into the
captured log gives the caller a single trace to inspect for errors and unexpected
rebuilds.

<details>
<summary>Read the full function</summary>

```python
def make(*targets):
    result = subprocess.run(["./pspdev.sh", "make", *targets], cwd=root, text=True,
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    if result.returncode:
        raise SystemExit(result.stdout)
    return result.stdout
```

</details>

### [`files`](../../tests/check-build.py#L24)

Snapshot relative paths and file bytes. Two output trees can then be compared
directly even when their absolute paths and modification times differ.

<details>
<summary>Read the full function</summary>

```python
def files(directory):
    return {p.relative_to(directory): p.read_bytes() for p in directory.rglob("*") if p.is_file()}
```

</details>
