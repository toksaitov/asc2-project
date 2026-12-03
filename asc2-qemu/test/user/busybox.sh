# busybox.sh DIR: BusyBox commands for the shell of BusyBox, run in DIR,
# which must be empty: files, text, pipes and the shell itself. Every
# command but the shell's own builtins is a program that the shell starts
# from the PATH. The output is the same under the kernel with the MMU and
# under qemu-alm with the launchers of user.sh.
#
# SPDX-License-Identifier: GPL-2.0-or-later

cd "$1" || exit 1
umask 022

# Files
mkdir -p work/sub
cd work
printf 'one\ntwo\nthree\nfour\nfive\nsix\n' > words
cp words sub/copy
cmp words sub/copy && echo "= cmp: the copy is the same"
mv sub/copy sub/moved
ln -s words link
touch empty
chmod 600 empty
ls
ls sub
wc -c words empty
[ -L link ] && [ -f link ] && echo "= link: a link to a file"
[ -w empty ] && [ ! -x empty ] && echo "= empty: writable, not executable"
find . -type f | sort
find . -name 'w*' -type f | xargs wc -c
dd if=words of=part bs=4 count=2 2> /dev/null
cat part
echo
du -s sub | cut -f 2
rm sub/moved
rmdir sub
ls

# Text
cat link | head -n 2
tail -n 2 words
sort words | tr a-z A-Z
sort -r words | uniq | head -n 3
grep -c o words
grep -n -v e words
sed -n 's/^t/T/p' words
awk '{ n += length($0) } END { print "= chars " n }' words
cut -c 1-2 words | sort | uniq -c
od -c words | head -n 2
hexdump -C words | head -n 2
expr 6 \* 7
basename /a/b/c.txt .txt
dirname /a/b/c.txt
yes ab | head -n 3
tee copy < words | wc -l
cmp words copy && echo "= tee: the copy is the same"

# Pipes
seq 1 100 | grep 7 | wc -l
seq 1 20 | awk '$1 % 3 == 0' | tr '\n' ' ' | sed 's/ $/\n/'
cat words | sort | tail -n 1 | tr a-z A-Z | wc -c
seq 1 5 | while read n; do echo "= read $n"; done | tail -n 2

# The Shell
f() { echo "= f: $# arguments: $*"; return 3; }
f a b c
echo "= f returned $?"
for w in $(cat words); do
    case $w in
    t*) echo "= case: $w begins with t" ;;
    *e) echo "= case: $w ends with e" ;;
    esac
done
echo "= math: $(( (7 * 6) % 5 + (1 << 10) ))"
i=0
while [ $i -lt 20 ] && env true; do
    i=$((i + 1))
done
echo "= started env true $i times"
sh -c 'echo "= sh -c: $0 $1 $2"; exit 5' zero one two
echo "= sh -c returned $?"
( cd /; pwd )
false || echo "= false failed"
cat << EOF
= here: $(echo document) of $(wc -l < words) lines
EOF
uname -m
cd ..
rm -r work
ls
echo "= done"
