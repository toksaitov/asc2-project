# env.sh: put the tools of the ASC2 SDK on the PATH of this terminal.
#
#     . /path/to/asc2-sdk/env.sh
#
# The shell reads the script (`.` or `source`); it is not started as a
# program, since a program cannot change the PATH of its shell.

# The folder of this file. bash and zsh name the file that is being read;
# a plain `sh` does not, and there the script is read from its own folder.
if [ -n "${BASH_SOURCE:-}" ]; then
    asc2_sdk=$BASH_SOURCE
elif [ -n "${ZSH_VERSION:-}" ]; then
    eval 'asc2_sdk=${(%):-%x}'
else
    asc2_sdk=./env.sh
fi
asc2_sdk=$(cd "$(dirname "$asc2_sdk")" 2> /dev/null && pwd)

if [ -x "$asc2_sdk/bin/asa" ]; then
    # macOS marks what a browser has downloaded and refuses to start it
    if [ "$(uname -s)" = Darwin ] && xattr -p com.apple.quarantine "$asc2_sdk" > /dev/null 2>&1; then
        xattr -dr com.apple.quarantine "$asc2_sdk"
    fi
    case ":$PATH:" in
    *":$asc2_sdk/bin:"*) ;;
    *) PATH=$asc2_sdk/bin:$PATH; export PATH ;;
    esac
    echo "ASC2 SDK: $asc2_sdk/bin is on the PATH of this terminal"
else
    echo "env.sh: change to the folder of the SDK first, then run:  . ./env.sh" >&2
fi
unset asc2_sdk
