# The session of matrix.sh on matrix.c, in firmware and under qemu-alm.
# GDB is connected to the server, which holds the program before its first
# instruction. Each operation follows its marker; matrix.sh gives the end
# of the session for each server.
set pagination off
set confirm off
echo == break\n
break matrix.c:34
continue
echo == bt\n
backtrace
echo == print\n
print a
print origin
echo == step\n
step
echo == finish\n
finish
echo == x/4i\n
x/4i $ip
echo == end\n
