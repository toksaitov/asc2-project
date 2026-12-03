# The session of matrix.sh on the kernel, under kgdb and in QEMU. GDB is
# connected to the server, which holds the kernel in kgdb's wait or before
# the loader's first instruction. Each operation follows its marker;
# matrix.sh gives the end of the session for each server.
set pagination off
set confirm off
# kgdb answers at the pace of the emulated console
set remotetimeout 60
echo == break\n
# The open of /kgdb-init, the first that a program makes
break do_sys_openat2
continue
echo == bt\n
# The frames of the kernel, down to the frame of the entry
backtrace 7
echo == print\n
print dfd
print *how
echo == step\n
step
echo == finish\n
finish
echo == x/4i\n
x/4i $ip
echo == end\n
