ACXXFLAGS =
# CXXFLAGS = $(ACXXFLAGS) -std=c++23 -lsqlite3 -Iinclude
CXXFLAGS = $(ACXXFLAGS) -std=c++23 -Iinclude $(shell pkg-config --cflags libnotify)
LDFLAGS = -lsqlite3 $(shell pkg-config --libs libnotify)

SRCS = main.cpp dbManager.cpp event.cpp action.cpp daemon.cpp threadPool.cpp
OBJS = $(addprefix obj/, $(SRCS:.cpp=.o))

all: main

main: $(OBJS) obj
	g++ $(CXXFLAGS) $(OBJS) -o main $(LDFLAGS)
	chmod +x main

obj:
	mkdir -p obj

obj/main.o: src/main.cpp | obj
	g++ $(CXXFLAGS) -c $< -o $@

obj/%.o: src/%.cpp include/%.h | obj
	g++ $(CXXFLAGS) -c $< -o $@

clean:
	rm -rf obj
