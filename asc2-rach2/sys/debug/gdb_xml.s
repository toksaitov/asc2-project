# The target's description that the debug server sends for
# `qXfer:features:read`: the four files of `asc2-tools/gdbstub`, copied into
# `gdb-xml/` by its `copy-xml.sh rach2`, each with a zero at its end.

.global gdb_target_xml
.global gdb_alm_core_xml
.global gdb_alm_sys_xml
.global gdb_alm_dot_xml

.section .data
gdb_target_xml:
    .incbin "sys/debug/gdb-xml/target.xml"
    .byte 0x0
gdb_alm_core_xml:
    .incbin "sys/debug/gdb-xml/alm-core.xml"
    .byte 0x0
gdb_alm_sys_xml:
    .incbin "sys/debug/gdb-xml/alm-sys.xml"
    .byte 0x0
gdb_alm_dot_xml:
    .incbin "sys/debug/gdb-xml/alm-dot.xml"
    .byte 0x0
