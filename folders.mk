# The recipes which use these paths unquoted require one plain shell word.
# Check overrides before a caller can use them in an include or shell command.
# The caller checks its resolved defaults once all of them are defined.
override FOLDER_SPECIALS:=* ? [ ] ' " \ ; & | < > ( ) { } ! ~ ` $$ \#
FOLDER_CHECK = $(if $(filter-out 1,$(words $($(1)))),$(error $(1) is empty or has a space: nothing was done))\
  $(if $(filter-out "$(strip $($(1)))","$($(1))"),$(error $(1) has a space around it: nothing was done))\
  $(foreach c,$(FOLDER_SPECIALS),$(if $(findstring $(c),$($(1))),$(error $(1) contains $(c): nothing was done)))
$(foreach v,$(FOLDER_VARIABLES),$(if $(findstring command line,$(origin $(v)))$(if $(findstring e,$(firstword $(filter-out --% %=%,$(MAKEFLAGS)))),$(findstring environment,$(origin $(v)))),$(if $(findstring $$,$(value $(v))),,$(call FOLDER_CHECK,$(v)))))
