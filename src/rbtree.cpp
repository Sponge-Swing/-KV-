#include "./../include/rbtree.h"
#include <chrono>
#include <string>
#include <iostream>

void RBTree::Destory(Node *root) {
  if (root == nullptr) {
    return;
  }
  Destory(root->_left);
  Destory(root->_right);
  delete root;
}

RBTree::Node* RBTree::copy(Node *root) {
  if (root == nullptr) {
    return nullptr;
  }
  Node *newnode = new Node(root->key, root->value);
  newnode->_color = root->_color;
  newnode->_parent = nullptr;
  newnode->expire_time = root->expire_time;
  newnode->is_deleted = root->is_deleted;
  newnode->_left = copy(root->_left);
  newnode->_right = copy(root->_right);
  if (newnode->_left) {
    newnode->_left->_parent = newnode;
  }
  if (newnode->_right) {
    newnode->_right->_parent = newnode;
  }
  return newnode;
}

bool RBTree::rb_insert(const std::string &key, const std::string &value) {
    if (_root == nullptr){
        _root = new Node(key, value);
        _root->_color = RBNode::BLACK;
        return true;
    }
    
    Node* current = _root;
    Node* parent = nullptr;
    
    while (current != nullptr) {
        parent = current;
        if (key < current->key) {
            current = current->_left;
        } else if (key > current->key) {
            current = current->_right;
        } else {
            current->value = value;
            current->expire_time = 0;
            current->is_deleted = false;
            return true;
        }
    }
    
    Node* new_node = new Node(key, value);
    new_node->_parent = parent;
    
    if (key < parent->key) {
        parent->_left = new_node;
    } else {
        parent->_right = new_node;
    }
    
    return true;
}

bool RBTree::rb_search(const std::string &key, const std::string &value) {
    Node* current = _root;
    while (current != nullptr) {
        if (key < current->key) {
            current = current->_left;
        } else if (key > current->key) {
            current = current->_right;
        } else {
            if (current->is_deleted) {
                return false;
            }
            return true;
        }
    }
    return false;
}

void RBTree::_InOrder(Node *root) {
    if (root == nullptr) {
        return;
    }
    _InOrder(root->_left);
    if (!root->is_deleted) {
        std::cout << root->key << ": " << root->value << std::endl;
    }
    _InOrder(root->_right);
}

int RBTree::_Height(Node *root) {
    if (root == nullptr) {
        return 0;
    }
    return 1 + std::max(_Height(root->_left), _Height(root->_right));
}

int RBTree::_size(Node *root) {
    if (root == nullptr) {
        return 0;
    }
    return 1 + _size(root->_left) + _size(root->_right);
}

bool RBTree::isBalance() {
    return RBCheck(_root, 0, -1);
}

bool RBTree::RBCheck(Node *root, int blackNum, const int refNum) {
    if (root == nullptr) {
        if (refNum == -1) {
            return true;
        }
        return blackNum == refNum;
    }
    
    if (root->_color == RBNode::RED) {
        if ((root->_left != nullptr && root->_left->_color == RBNode::RED) ||
            (root->_right != nullptr && root->_right->_color == RBNode::RED)) {
            return false;
        }
    } else {
        blackNum++;
    }
    
    return RBCheck(root->_left, blackNum, refNum) && RBCheck(root->_right, blackNum, refNum);
}

uint64_t getCurrentTimeMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()
    ).count();
}