CC 				= clang
CC_FLAGS 		= -Wall -Wextra -pedantic
SRC             = $(wildcard src/*.c progs/*.c)
TIDY            = clang-tidy
TIDYFLAGS       = -- -Iinclude

.PHONY			: all

all				:
				$(MAKE) --directory src
				$(MAKE) --directory progs

clean			:
				$(MAKE) --directory src clean
				$(MAKE) --directory progs clean
				rm -f *.o $(OBJS)

check:
	$(TIDY) $(SRC) $(TIDYFLAGS)
