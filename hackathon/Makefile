# AegisRT Hackathon - sensor-capable drone perception module (separate QNX module).
#
#   make            build the host vision unit test
#   make test       build + run host tests (vision, thermal, ego, capture and loop)
#   make qnx        cross-compile QNX adapter and portable cores (qcc)
#
# The QNX capture adapter requires an already-configured context and buffers.

CC      ?= gcc
QCC     ?= qcc
TARGET  ?= gcc_ntox86_64
CFLAGS  ?= -O2 -Wall
CORE    := ../core
TESTS   := ../tests

all: test-vision

test-vision: test-vision.c vision.c vision.h
	$(CC) $(CFLAGS) -o $@ test-vision.c vision.c -lm

test-thermal-detection: test-thermal-detection.c thermal-detection.c thermal-detection.h vision.h $(CORE)/detector.c $(CORE)/detector.h $(CORE)/observation.h
	$(CC) $(CFLAGS) -o $@ test-thermal-detection.c thermal-detection.c $(CORE)/detector.c -lm

test-flight-loop: test-flight-loop.c flight-loop.c flight-loop.h frame-source.h capture-adapter.c capture-adapter.h thermal-detection.c thermal-detection.h $(CORE)/detector.c $(CORE)/ego-motion.c
	$(CC) $(CFLAGS) -std=c11 -o $@ test-flight-loop.c flight-loop.c capture-adapter.c thermal-detection.c $(CORE)/detector.c $(CORE)/ego-motion.c -lm

qnx: vision-qnx.o thermal-detection-qnx.o detector-qnx.o ego-motion-qnx.o focus-af-qnx.o flight-loop-qnx.o capture-adapter-qnx.o camera-qnx.o

vision-qnx.o: vision.c vision.h
	$(QCC) -V$(TARGET) $(CFLAGS) -c vision.c -o $@

thermal-detection-qnx.o: thermal-detection.c thermal-detection.h vision.h $(CORE)/detector.h $(CORE)/observation.h
	$(QCC) -V$(TARGET) $(CFLAGS) -c thermal-detection.c -o $@

detector-qnx.o: $(CORE)/detector.c $(CORE)/detector.h
	$(QCC) -V$(TARGET) $(CFLAGS) -c $(CORE)/detector.c -o $@

ego-motion-qnx.o: $(CORE)/ego-motion.c $(CORE)/ego-motion.h
	$(QCC) -V$(TARGET) $(CFLAGS) -c $(CORE)/ego-motion.c -o $@

focus-af-qnx.o: $(CORE)/focus-af.c $(CORE)/focus-af.h
	$(QCC) -V$(TARGET) $(CFLAGS) -c $(CORE)/focus-af.c -o $@

flight-loop-qnx.o: flight-loop.c flight-loop.h frame-source.h thermal-detection.h
	$(QCC) -V$(TARGET) $(CFLAGS) -std=c11 -c flight-loop.c -o $@

capture-adapter-qnx.o: capture-adapter.c capture-adapter.h frame-source.h
	$(QCC) -V$(TARGET) $(CFLAGS) -std=c11 -c capture-adapter.c -o $@

camera-qnx.o: camera-qnx.c camera-qnx.h capture-adapter.h
	$(QCC) -V$(TARGET) $(CFLAGS) -std=c11 -c camera-qnx.c -o $@

test: test-vision test-thermal-detection test-flight-loop
	./test-vision
	./test-thermal-detection
	./test-flight-loop
	$(CC) $(CFLAGS) -o test-ego-motion $(TESTS)/test-ego-motion.c $(CORE)/ego-motion.c -lm
	./test-ego-motion

clean:
	rm -f test-vision test-thermal-detection test-flight-loop test-ego-motion *-qnx.o

.PHONY: all qnx test clean
