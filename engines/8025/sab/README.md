# SAB (old name of FAB)

The native script extensions of the `8025_webm` engine are now **FAB**:
sources, functions and documentation in [`../fab`](../fab/README.md), every
script function named `fab_*`.

This folder only keeps the old names working: `sab_compat.h` makes
`fab_register_functions()` register each `fab_*` function a second time
under its `sab_*` name (`sab_profile` = `fab_profile`, `sab_postfx_load` =
`fab_postfx_load`, ...), same code and same arguments. Paks written for SAB
run unchanged; new scripts should call the `fab_*` names. The core's engine
detection counts both prefixes. Deleting this folder and its `#include` in
`fab/fab.c` removes the old names.
