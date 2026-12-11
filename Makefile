CXX      ?= g++
CXXFLAGS ?= -std=c++17 -Wall -Wextra -Wpedantic -I. -Iinclude -Isrc -Itest
STACK_INC  = src/stash/detail
COMMON_INC = test
RM        = del /F /Q

.DELETE_ON_ERROR:

.PHONY: all test_stack test_queue test_sort test_commit_repository test_fnv1a test_repository_storage test_repository_persistence header-check module-check run clean

all: test_stack test_queue test_sort test_commit_repository test_fnv1a test_repository_storage test_repository_persistence header-check module-check minigit

test_fnv1a: test/test_fnv1a.cpp src/repository/detail/fnv1a.cpp
	$(CXX) $(CXXFLAGS) $^ -o $@

test_repository_storage: test/test_repository_storage.cpp src/repository/detail/repository_storage.cpp src/repository/detail/fnv1a.cpp
	$(CXX) $(CXXFLAGS) $^ -o $@

test_repository_persistence: test/test_repository_persistence.cpp src/model/commit.cpp src/model/branch.cpp src/repository/repository.cpp src/repository/detail/repository_storage.cpp src/repository/detail/fnv1a.cpp
	$(CXX) $(CXXFLAGS) $^ -o $@

test_stack: test/test_stack.cpp $(STACK_INC)/stack.h test/common.h
	$(CXX) $(CXXFLAGS) -I$(STACK_INC) -I$(COMMON_INC) $< -o $@

test_queue: test/test_queue.cpp test/common.h
	$(CXX) $(CXXFLAGS) -I$(COMMON_INC) $< -o $@

test_sort: test/test_sort.cpp test/common.h
	$(CXX) $(CXXFLAGS) -I$(COMMON_INC) $< -o $@

test_commit_repository: test/test_commit_branch_repository.cpp src/model/commit.cpp src/model/branch.cpp src/repository/repository.cpp src/repository/detail/repository_storage.cpp src/repository/detail/fnv1a.cpp
	$(CXX) $(CXXFLAGS) $^ -o $@

# The full CLI link is deferred until the Track B service implementations exist.
minigit: main.cpp
	$(CXX) $(CXXFLAGS) main.cpp -o minigit

header-check:
	$(CXX) $(CXXFLAGS) -fsyntax-only test/public_headers_compile.cpp

module-check:
	$(CXX) $(CXXFLAGS) -fsyntax-only \
		src/model/commit.cpp \
		src/model/branch.cpp \
		src/repository/repository.cpp \
		src/repository/detail/repository_storage.cpp \
		src/repository/detail/fnv1a.cpp \
		src/staging/staging_area.cpp \
		src/stash/stash_manager.cpp \
		src/sorting/sorting_service.cpp \
		src/cli/command_dispatcher.cpp

run: all
	./test_stack
	./test_queue
	./test_sort
	./test_commit_repository
	./test_fnv1a
	./test_repository_storage
	./test_repository_persistence

clean:
	$(RM) test_stack.exe test_queue.exe test_sort.exe test_commit_repository.exe test_fnv1a.exe test_repository_storage.exe test_repository_persistence.exe minigit.exe 2>NUL || ver >NUL
