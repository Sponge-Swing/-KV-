# Makefile for Kvstore project

# Compiler settings
CXX = g++
CXXFLAGS = -std=c++11 -Wall -Wextra -O2 -Iinclude

# Project structure
SRC_DIR = src
INCLUDE_DIR = include
TEST_DIR = tests

# Source files
SRC_FILES = $(SRC_DIR)/rbtree.cpp $(SRC_DIR)/hash.cpp $(SRC_DIR)/aof.cpp \
            $(SRC_DIR)/skiplist.cpp $(SRC_DIR)/kvstore_engine_skiplist.cpp \
            $(SRC_DIR)/kvstore_engine_hash.cpp $(SRC_DIR)/kvstore_engine_rbtree.cpp

# Object files
OBJ_FILES = $(SRC_FILES:.cpp=.o)

# Executable
TARGET = kvstore

# Test files
TEST_FILES = $(TEST_DIR)/test_storage_engine.cpp
TEST_EXEC = test_kvstore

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

# Clean
clean:
	rm -f $(OBJ_FILES) $(TARGET) $(TEST_EXEC)

# Phony targets
.PHONY: all test clean
