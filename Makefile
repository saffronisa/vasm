# Unix, using gcc

CC = gcc
TARGET =
TARGETEXTENSION =

CCOUT = -o $(DUMMY)
#CFLAGS = -c -std=c99 -O2 -pedantic -Wno-long-long -Wno-shift-count-overflow -DUNIX $(OUTFMTS)
CFLAGS = -g -c -std=c99 -pedantic -Wno-long-long -Wno-shift-count-overflow -DUNIX $(OUTFMTS)

LD = $(CC)
LDOUT = $(CCOUT)
LDFLAGS = -lm

RM = rm -f

include make.rules
