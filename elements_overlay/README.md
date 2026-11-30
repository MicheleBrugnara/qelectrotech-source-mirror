# Elements overlay (personal fork)

`elements/` is a git submodule of the upstream collection and cannot be
changed from this repository. Files in this folder are copied over the
packaged collection by `tools/apply_elements_overlay.sh` during the Windows
and macOS builds, using the same relative paths. Paths listed in
`REMOVE.txt` are deleted from the packaged collection.

Symbols here have every terminal named (I0.0, Q0.0, L+, M, 1M ...), so the
tables and wiring lists can show and connect them by name.
