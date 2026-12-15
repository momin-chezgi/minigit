CXX      ?= g++
CXXFLAGS ?= -std=c++23 -Wall -Wextra -Wpedantic -I. -Iinclude -Isrc -Itest
STACK_INC  = src/stash/detail
COMMON_INC = test

.PHONY: all test_stack test_queue test_sort test_fnv1a test_commit_repository test_repository_storage test_repository_persistence test_staging_area test_stash_manager test_sorting_service test_cli test_cli_e2e header-check module-check run clean

all: test_stack test_queue test_sort test_fnv1a test_commit_repository test_repository_storage test_repository_persistence test_staging_area test_stash_manager test_sorting_service test_cli test_cli_e2e header-check module-check minigit

test_stack: test/test_stack.cpp $(STACK_INC)/stack.hpp test/common.hpp
	$(CXX) $(CXXFLAGS) -I$(STACK_INC) -I$(COMMON_INC) $< -o $@

test_queue: test/test_queue.cpp test/common.hpp
	$(CXX) $(CXXFLAGS) -I$(COMMON_INC) $< -o $@

test_sort: test/test_sort.cpp test/common.hpp
	$(CXX) $(CXXFLAGS) -I$(COMMON_INC) $< -o $@

test_fnv1a: test/test_fnv1a.cpp src/repository/detail/fnv1a.cpp src/repository/detail/fnv1a.hpp
	$(CXX) $(CXXFLAGS) $< src/repository/detail/fnv1a.cpp -o $@

test_commit_repository: test/test_commit_branch_repository.cpp src/model/commit.cpp src/model/branch.cpp src/repository/repository.cpp src/repository/detail/repository_storage.cpp src/repository/detail/fnv1a.cpp
	$(CXX) $(CXXFLAGS) $^ -o $@

test_repository_storage: test/test_repository_storage.cpp src/repository/detail/repository_storage.cpp src/repository/detail/fnv1a.cpp
	$(CXX) $(CXXFLAGS) $^ -o $@

test_repository_persistence: test/test_repository_persistence.cpp src/model/commit.cpp src/model/branch.cpp src/repository/repository.cpp src/repository/detail/repository_storage.cpp src/repository/detail/fnv1a.cpp
	$(CXX) $(CXXFLAGS) $^ -o $@

test_staging_area: test/test_staging_area.cpp src/staging/staging_area.cpp src/model/commit.cpp src/model/branch.cpp src/repository/repository.cpp src/repository/detail/repository_storage.cpp src/repository/detail/fnv1a.cpp test/common.hpp src/staging/detail/queue.hpp
	$(CXX) $(CXXFLAGS) -I$(COMMON_INC) test/test_staging_area.cpp src/staging/staging_area.cpp src/model/commit.cpp src/model/branch.cpp src/repository/repository.cpp src/repository/detail/repository_storage.cpp src/repository/detail/fnv1a.cpp -o $@

test_stash_manager: test/test_stash_manager.cpp src/stash/stash_manager.cpp src/staging/staging_area.cpp test/common.hpp src/stash/detail/stack.hpp src/staging/detail/queue.hpp
	$(CXX) $(CXXFLAGS) -I$(COMMON_INC) test/test_stash_manager.cpp src/stash/stash_manager.cpp src/staging/staging_area.cpp -o $@

test_sorting_service: test/test_sorting_service.cpp src/sorting/sorting_service.cpp src/cli/command_dispatcher.cpp src/staging/staging_area.cpp src/stash/stash_manager.cpp src/model/commit.cpp src/model/branch.cpp src/repository/repository.cpp src/repository/detail/repository_storage.cpp src/repository/detail/fnv1a.cpp test/common.hpp src/sorting/detail/sorting_helpers.hpp src/sorting/detail/insertion_sort.hpp src/sorting/detail/merge_sort.hpp src/sorting/detail/radix_sort.hpp
	$(CXX) $(CXXFLAGS) -I$(COMMON_INC) test/test_sorting_service.cpp src/sorting/sorting_service.cpp src/cli/command_dispatcher.cpp src/staging/staging_area.cpp src/stash/stash_manager.cpp src/model/commit.cpp src/model/branch.cpp src/repository/repository.cpp src/repository/detail/repository_storage.cpp src/repository/detail/fnv1a.cpp -o $@

test_cli: test/test_cli.cpp src/cli/command_dispatcher.cpp src/model/commit.cpp src/model/branch.cpp src/repository/repository.cpp src/repository/detail/repository_storage.cpp src/repository/detail/fnv1a.cpp src/staging/staging_area.cpp src/stash/stash_manager.cpp src/sorting/sorting_service.cpp test/common.hpp
	$(CXX) $(CXXFLAGS) -I$(COMMON_INC) test/test_cli.cpp src/cli/command_dispatcher.cpp src/model/commit.cpp src/model/branch.cpp src/repository/repository.cpp src/repository/detail/repository_storage.cpp src/repository/detail/fnv1a.cpp src/staging/staging_area.cpp src/stash/stash_manager.cpp src/sorting/sorting_service.cpp -o $@

test_cli_e2e: test/test_cli_e2e.cpp test/common.hpp minigit
	$(CXX) $(CXXFLAGS) -I$(COMMON_INC) test/test_cli_e2e.cpp -o $@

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
	./test_fnv1a
	./test_commit_repository
	./test_repository_storage
	./test_repository_persistence
	./test_staging_area
	./test_stash_manager
	./test_sorting_service
	./test_cli
	./test_cli_e2e ./minigit

clean:
	$(RM) test_stack test_queue test_sort test_fnv1a test_commit_repository test_repository_storage test_repository_persistence test_staging_area test_stash_manager test_sorting_service test_cli test_cli_e2e minigit test_stack.exe test_queue.exe test_sort.exe test_fnv1a.exe test_commit_repository.exe test_repository_storage.exe test_repository_persistence.exe test_staging_area.exe test_stash_manager.exe test_sorting_service.exe test_cli.exe test_cli_e2e.exe minigit.exe
