# Read this file from the unpacked SDK directory with ". ./env.sh".
if [ ! -x ./bin/asa ]; then
    echo "Change to the unpacked SDK directory and run . ./env.sh" >&2
    return 1
fi
case "$PATH:" in
    "$(pwd -P)/bin:"*) ;;
    *) PATH="$(pwd -P)/bin${PATH:+:$PATH}"; export PATH ;;
esac
