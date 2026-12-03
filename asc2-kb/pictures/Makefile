# Makes the pictures of the front page, ../../Readme.md: the diagrams, and the
# animated pictures of the showcase from a run of `tour` on the emulator. Every
# picture can be made again from the sources but chip.png, chip-glide.gif and
# support.png.
#
#   tools/diagrams.py  draws the diagrams as SVG files, each for GitHub's light
#                      theme and for its dark theme: system, accelerator,
#                      instruction, gain, cells, platform, bus, and emulator
#   tools/film.py      turns the frames of a run on the emulator into an
#                      animated GIF or a PNG
#   emulator.txt       the left part of the emulator's screen after `ls` at the
#                      shell, as text; the emulator diagrams are drawn from its
#                      top 13 rows
#   chip.png           the layout of the chip, from the picture that the build
#                      of ttsky26e-almurut2 on GitHub makes of the layout
#   chip-glide.gif     wires of the chip in 3D, recorded by hand in the Tiny
#                      Tapeout Explorer, which opens the layout that the build
#                      of the chip publishes
#   support.png        the emblem of the American University of Central Asia
#                      with the line on the fund that supports the work, the
#                      same picture as on the page of the chip
#   the other *.gif    the screen of the machine while the kernel runs `tour`
#                      with nobody at the button, one for each program of the
#                      tour, and title.gif, the last scene of `film`
#
# `make` needs Python 3 with Pillow, and the kernel with its disk and the tools
# of the platform, which `make` in ../../asc2-tests builds. `make diagrams`
# draws the diagrams alone. `make films` runs `tour` on the emulator without a
# screen (../../asc2-tools/reftrace), which writes every frame that reaches the
# screen of the machine to build/tour.film with the time of the bridge's clock,
# and cuts the animated pictures out of it. A picture plays at the speed of that
# clock: for each of its 20 steps in a second it shows the frame that the
# screen held at that moment.

FOLDER_VARIABLES=BUILD_DIR RACH2_DIR
include ../../folders.mk

REFTRACE=../../asc2-tools/reftrace/asc_reftrace
RACH2_DIR=../../asc2-rach2
KERNEL=$(RACH2_DIR)/build/rach2.bin
DISK=$(RACH2_DIR)/build/system.img
TOUR_IN=../../asc2-tests/kernel/tour.in
BUILD_DIR=build
TOUR=$(BUILD_DIR)/tour.film
FILM=python3 -I tools/film.py

.PHONY: all
all: diagrams films

.PHONY: diagrams
diagrams:
	python3 -I tools/diagrams.py .

# Every frame that reaches the screen while the kernel runs `tour` with
# nobody at the button
$(TOUR): $(KERNEL) $(DISK) $(TOUR_IN)
	@mkdir -p $(BUILD_DIR)
	$(REFTRACE) -q -r -n 100000000 -d $(DISK) -i $(TOUR_IN) -o $(BUILD_DIR)/tour.out -m $@ $(KERNEL)

# The seconds are those of the bridge's clock in that run. The pictures of the
# showcase have a clear margin, so that a narrow page that puts two of them one
# above the other keeps them apart.
.PHONY: films
films: $(TOUR)
	$(FILM) gif $(TOUR) title.gif  472.6 481.0 -s 4 -e 4
	$(FILM) gif $(TOUR) shapes.gif 16.5  46.2 -m 8
	$(FILM) gif $(TOUR) flight.gif 58.0  79.4 -m 8
	$(FILM) gif $(TOUR) race.gif   92.5  123.0 -e 3 -m 8
	$(FILM) gif $(TOUR) pilot.gif  142.0 187.0 -m 8
	$(FILM) gif $(TOUR) fence.gif  200.5 230.0 -m 8
	$(FILM) gif $(TOUR) scope.gif  244.5 267.5 -m 8
	$(FILM) gif $(TOUR) guess.gif  280.0 315.0 -m 8
	$(FILM) gif $(TOUR) sched.gif  330.5 354.4 -m 8
	$(FILM) gif $(TOUR) mark.gif   372.0 398.0 -e 3 -m 8
	$(FILM) gif $(TOUR) film.gif   423.2 472.4 -m 8

.PHONY: clean
clean:
	rm -rf "$(BUILD_DIR)"

# The folder variables listed at the top, now that all of them are set
$(foreach v,$(FOLDER_VARIABLES),$(call FOLDER_CHECK,$(v)))
