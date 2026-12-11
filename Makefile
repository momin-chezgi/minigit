CXX      ?= g++
CXXFLAGS ?= -std=c++23 -Wall -Wextra -Wpedantic -I. -Iinclude -Isrc -Itest
STACK_INC  = src/stash/detail
COMMON_INC = test
RM        = del /F /Q

.PHONY: all test_stack test_queue test_sort test_commit_repository test_staging_area test_stash_manager header-check module-check run clean

all: test_stack test_queue test_sort test_commit_repository test_staging_area test_stash_manager header-check module-check minigit

test_stack: test/test_stack.cpp $(STACK_INC)/stack.h test/common.h
	$(CXX) $(CXXFLAGS) -I$(STACK_INC) -I$(COMMON_INC) $< -o $@

test_queue: test/test_queue.cpp test/common.h
	$(CXX) $(CXXFLAGS) -I$(COMMON_INC) $< -o $@

test_sort: test/test_sort.cpp test/common.h
	$(CXX) $(CXXFLAGS) -I$(COMMON_INC) $< -o $@

test_commit_repository: test/test_commit_branch_repository.cpp src/model/commit.cpp src/model/branch.cpp src/repository/repository.cpp src/repository/detail/repository_storage.cpp src/repository/detail/fnv1a.cpp
	$(CXX) $(CXXFLAGS) $^ -o $@

test_staging_area: test/test_staging_area.cpp src/staging/staging_area.cpp src/model/commit.cpp src/model/branch.cpp src/repository/repository.cpp src/repository/detail/repository_storage.cpp src/repository/detail/fnv1a.cpp test/common.h src/staging/detail/queue.h
	$(CXX) $(CXXFLAGS) -I$(COMMON_INC) test/test_staging_area.cpp src/staging/staging_area.cpp src/model/commit.cpp src/model/branch.cpp src/repository/repository.cpp src/repository/detail/repository_storage.cpp src/repository/detail/fnv1a.cpp -o $@

test_stash_manager: test/test_stash_manager.cpp src/stash/stash_manager.cpp src/staging/staging_area.cpp test/common.h src/stash/detail/stack.h src/staging/detail/queue.h
	$(CXX) $(CXXFLAGS) -I$(COMMON_INC) test/test_stash_manager.cpp src/stash/stash_manager.cpp src/staging/staging_area.cpp -o $@

test_cli: test/test_cli.cpp src/cli/command_dispatcher.cpp src/model/commit.cpp src/model/branch.cpp src/repository/repository.cpp src/repository/detail/repository_storage.cpp src/repository/detail/fnv1a.cpp src/staging/staging_area.cpp src/stash/stash_manager.cpp src/sorting/sorting_service.cpp test/common.h
	$(CXX) $(CXXFLAGS) -I$(COMMON_INC) test/test_cli.cpp src/cli/command_dispatcher.cpp src/model/commit.cpp src/model/branch.cpp src/repository/repository.cpp src/repository/detail/repository_storage.cpp src/repository/detail/fnv1a.cpp src/staging/staging_area.cpp src/stash/stash_manager.cpp src/sorting/sorting_service.cpp -o $@

minigit: main.cpp src/cli/command_dispatcher.cpp src/model/commit.cpp src/model/branch.cpp src/repository/repository.cpp src/repository/detail/repository_storage.cpp src/repository/detail/fnv1a.cpp src/staging/staging_area.cpp src/stash/stash_manager.cpp src/sorting/sorting_service.cpp
	$(CXX) $(CXXFLAGS) main.cpp src/cli/command_dispatcher.cpp src/model/commit.cpp src/model/branch.cpp src/repository/repository.cpp src/repository/detail/repository_storage.cpp src/repository/detail/fnv1a.cpp src/staging/staging_area.cpp src/stash/stash_manager.cpp src/sorting/sorting_service.cpp -o minigit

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
	./test_staging_area
	./test_stash_manager

clean:
	$(RM) test_stack.exe test_queue.exe test_sort.exe test_commit_repository.exe test_staging_area.exe test_stash_manager.exe minigit.exe 2>NUL || ver >NUL
