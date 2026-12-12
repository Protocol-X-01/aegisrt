# AegisRT - QNX SDP 8.0 build (Milestones 1-3)
#
# Build on a host with QNX SDP 8.0 in PATH (qcc available). The -Vgcc_ntox86_64
# target is the standard QNX x86_64 little-endian build (the SDP default); this
# is the QNX-specific build evidence for the submission. Verify with `qcc -V`.
#
#   make -C qnx            # build all services into ../bin
#   make -C qnx clean
#
# Services:
#   track-manager      long-lived service; association + stale-track grid planner
#   sensor-replay      Milestone 1 producer (point observations)
#   frame-source       Milestone 3 producer (synthetic thermal frames)
#   detector-service   Milestone 3 perception service (thermal-blob detector)
#   supervisor         spawns + restarts a worker, logs timing

QCC     ?= qcc
TARGET  ?= gcc_ntox86_64
CFLAGS  ?= -g -O2 -V$(TARGET) -Wc,-Wall
# -lsocket: the services use Unix-domain sockets for IPC (this QNX image does
# not route Neutrino name/channel messages between processes).
LDFLAGS ?= -lsocket

ROOT   := ..
CORE   := $(ROOT)/core
BIN    := $(ROOT)/bin
IPCSOCK := $(CORE)/ipc-socket.c

PROGS  := $(BIN)/track-manager $(BIN)/sensor-replay $(BIN)/supervisor \
          $(BIN)/detector-service $(BIN)/frame-source

all: $(PROGS)

$(BIN):
	mkdir -p $(BIN)

$(BIN)/track-manager: $(CORE)/track-manager.c $(CORE)/observation.h $(CORE)/grid-search.c $(IPCSOCK) | $(BIN)
	$(QCC) $(CFLAGS) -o $@ $(CORE)/track-manager.c $(CORE)/grid-search.c $(IPCSOCK) -lm $(LDFLAGS)

$(BIN)/sensor-replay: $(CORE)/sensor-replay.c $(CORE)/observation.h $(IPCSOCK) | $(BIN)
	$(QCC) $(CFLAGS) -o $@ $(CORE)/sensor-replay.c $(IPCSOCK) $(LDFLAGS)

$(BIN)/supervisor: $(CORE)/supervisor.c | $(BIN)
	$(QCC) $(CFLAGS) -o $@ $(CORE)/supervisor.c $(LDFLAGS)

$(BIN)/detector-service: $(CORE)/detector-service.c $(CORE)/observation.h $(CORE)/detector.c $(IPCSOCK) | $(BIN)
	$(QCC) $(CFLAGS) -o $@ $(CORE)/detector-service.c $(CORE)/detector.c $(IPCSOCK) -lm $(LDFLAGS)

$(BIN)/frame-source: $(CORE)/frame-source.c $(CORE)/observation.h $(IPCSOCK) | $(BIN)
	$(QCC) $(CFLAGS) -o $@ $(CORE)/frame-source.c $(IPCSOCK) -lm $(LDFLAGS)

clean:
	rm -rf $(BIN)

.PHONY: all clean
