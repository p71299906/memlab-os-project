CC := gcc
CFLAGS := -std=c11 -O2 -Wall -Wextra -Wpedantic

.PHONY: all clean test

all: memlab-core

memlab-core: memlab.c
	$(CC) $(CFLAGS) memlab.c -o memlab-core

test: memlab-core
	printf '{"mode":"allocation","algorithm":"first","memory_size":100,"request_size":30,"request_id":1}\n' | ./memlab-core
	printf '{"mode":"replacement","algorithm":"fifo","frame_count":3,"reference_string":[7,0,1,2,0,3,0,4,2,3,0,3,2,1,2,0,1,7,0,1]}\n' | ./memlab-core

clean:
	rm -f memlab-core
