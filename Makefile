# Makefile for Kvstore project

# Compiler settings
CXX = g++
CXXFLAGS = -std=c++17 -Wall -Wextra -O2 -Iinclude -pthread

# Project structure
SRC_DIR = src
INCLUDE_DIR = include
TEST_DIR = tests

# Source files
SRC_FILES = $(SRC_DIR)/rbtree.cpp $(SRC_DIR)/hash.cpp $(SRC_DIR)/aof.cpp \
            $(SRC_DIR)/skiplist.cpp $(SRC_DIR)/kvstore_engine_skiplist.cpp \
            $(SRC_DIR)/kvstore_engine_hash.cpp $(SRC_DIR)/kvstore_engine_rbtree.cpp \
            $(SRC_DIR)/lazy_expiration.cpp $(SRC_DIR)/periodic_expiration.cpp \
            $(SRC_DIR)/expiration_manager.cpp $(SRC_DIR)/eviction_policy.cpp \
            $(SRC_DIR)/protocol.cpp $(SRC_DIR)/Reactor.cpp $(SRC_DIR)/multi_engine_router.cpp \
            $(SRC_DIR)/memory_pool.cpp

# Object files
OBJ_FILES = $(SRC_FILES:.cpp=.o)

# Executable
TARGET = kvstore

# Test files
TEST_FILES = $(TEST_DIR)/test_storage_engine.cpp
TEST_EXEC = test_kvstore

# Expiration test
EXPIRATION_TEST_FILES = $(TEST_DIR)/test_expiration.cpp
EXPIRATION_TEST_EXEC = test_expiration

# Eviction test
EVICTION_TEST_FILES = $(TEST_DIR)/test_eviction.cpp
EVICTION_TEST_EXEC = test_eviction

# Focused performance test
FOCUSED_PERFORMANCE_TEST_FILES = $(TEST_DIR)/test_focused_performance.cpp
FOCUSED_PERFORMANCE_TEST_EXEC = test_focused_performance

# Default target
all: $(TARGET)

# Build executable
$(TARGET): $(OBJ_FILES) $(SRC_DIR)/main.cpp
	$(CXX) $(CXXFLAGS) -o $(TARGET) $(SRC_DIR)/main.cpp $(OBJ_FILES)

# Build object files
%.o: %.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

# Build test executable
test: $(OBJ_FILES) $(TEST_FILES)
	$(CXX) $(CXXFLAGS) -o $(TEST_EXEC) $(TEST_FILES) $(OBJ_FILES)
	./$(TEST_EXEC)

# Build expiration test executable
test-expiration: $(OBJ_FILES) $(EXPIRATION_TEST_FILES)
	$(CXX) $(CXXFLAGS) -o $(EXPIRATION_TEST_EXEC) $(EXPIRATION_TEST_FILES) $(OBJ_FILES)
	./$(EXPIRATION_TEST_EXEC)

# Build eviction test executable
test-eviction: $(OBJ_FILES) $(EVICTION_TEST_FILES)
	$(CXX) $(CXXFLAGS) -o $(EVICTION_TEST_EXEC) $(EVICTION_TEST_FILES) $(OBJ_FILES)
	./$(EVICTION_TEST_EXEC)

# Build focused performance test executable
test-focused-performance: $(OBJ_FILES) $(FOCUSED_PERFORMANCE_TEST_FILES)
	$(CXX) $(CXXFLAGS) -o $(FOCUSED_PERFORMANCE_TEST_EXEC) $(FOCUSED_PERFORMANCE_TEST_FILES) $(OBJ_FILES)

# Clean
clean:
	rm -f $(OBJ_FILES) $(TARGET) $(TEST_EXEC) $(EXPIRATION_TEST_EXEC) $(EVICTION_TEST_EXEC) $(FOCUSED_PERFORMANCE_TEST_EXEC)

# Phony targets
.PHONY: all test test-expiration test-eviction test-focused-performance clean
