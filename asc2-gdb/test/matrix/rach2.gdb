# The session of matrix.sh on Rach2's debug server. GDB is connected to the
# server, which holds the kernel in its wait for a debugger at start.
# matrix.sh writes the folder of the built programs into the path of the
# shell. Each operation follows its marker. The write to the boot ROM fails
# and ends the file, as an error ends a file of GDB's commands; matrix.sh
# gives the end.
set pagination off
set confirm off
# The server answers at the pace of the emulated console
set remotetimeout 60
echo == exec\n
# The first instruction of the shell, the first program, and its symbols
monitor exec ish
continue
add-symbol-file @BIN@/ish
frame
echo == user\n
# A breakpoint in the program, and its frames
break main
continue
backtrace
echo == break\n
# The path of motd, the first file that the shell opens, as the kernel
# parses it
break parse_path
continue
echo == bt\n
# The frames of the kernel, the trap of the system call, and the shell's
backtrace
echo == print\n
print path
print current_proc->pid
print Prompt
echo == step\n
# With the breakpoints taken away, finish runs on to the caller: GCC's
# inlined head of parse_path calls the rest of it, parse_path.part.0
delete
step
echo == finish\n
finish
echo == x/4i\n
x/4i $ip
echo == write\n
# The memory of the kernel, and the program's text, each written and put
# back; the boot ROM is read, and a write there is refused
set var path[0] = 'M'
print path
set var path[0] = 'm'
set var Prompt[0] = '%'
print Prompt
set var Prompt[0] = '$'
x/3i 0x80800000
set var *(int *) 0x80800000 = 0
