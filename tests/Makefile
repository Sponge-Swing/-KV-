# Makefile for KVStore tests

CXX = g++
CXXFLAGS = -std=c++17 -Wall -Wextra -O2 -I../include -pthread

# 目标文件
TEST_EXEC = test_all

# 源文件
SRC = test_all.cpp

# 依赖的对象文件
OBJ = ../src/rbtree.o ../src/hash.o ../src/aof.o ../src/skiplist.o \
      ../src/kvstore_engine_skiplist.o ../src/kvstore_engine_hash.o ../src/kvstore_engine_rbtree.o \
      ../src/lazy_expiration.o ../src/periodic_expiration.o ../src/expiration_manager.o \
      ../src/eviction_policy.o ../src/protocol.o ../src/Reactor.o ../src/multi_engine_router.o \
      ../src/memory_pool.o

# 编译规则
all: $(TEST_EXEC)

$(TEST_EXEC): $(SRC) $(OBJ)
	$(CXX) $(CXXFLAGS) -o $(TEST_EXEC) $(SRC) $(OBJ)

# 清理规则
clean:
	rm -f $(TEST_EXEC)
	rm -f *.log

# 运行测试
run: $(TEST_EXEC)
	./$(TEST_EXEC)

.PHONY: all clean run