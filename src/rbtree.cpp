#include "./../include/rbtree.h"
#include <shared_mutex>
#include <string>
#include <iostream>
#include <mutex>

#if USE_MEMORY_POOL_IN_RBTREE
RBNode::RBNode(const std::string& k, const std::string& v)
    : key(k.begin(), k.end()), value(v.begin(), v.end()),
      _color(RED), _left(nullptr), _right(nullptr), _parent(nullptr) {}
#else
RBNode::RBNode(const std::string& k, const std::string& v)
    : key(k), value(v),
      _color(RED), _left(nullptr), _right(nullptr), _parent(nullptr) {}
#endif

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
    
#if USE_MEMORY_POOL_IN_RBTREE
    Node *newnode = new Node(std::string(root->key.begin(), root->key.end()),
                             std::string(root->value.begin(), root->value.end()));
#else
    Node *newnode = new Node(root->key, root->value);
#endif
    
    newnode->_color = root->_color;
    newnode->_parent = nullptr;
    newnode->_left = copy(root->_left);
    if (newnode->_left) {
        newnode->_left->_parent = newnode;
    }
    newnode->_right = copy(root->_right);
    if (newnode->_right) {
        newnode->_right->_parent = newnode;
    }
    return newnode;
}

void RBTree::RotateL(Node* parent) {
    Node* subR = parent->_right;
    Node* subRL = subR->_left;
    parent->_right = subRL;
    if (subRL) {
        subRL->_parent = parent;
    }
    Node* pParent = parent->_parent;
    subR->_left = parent;
    parent->_parent = subR;
    if (pParent == nullptr) {
        _root = subR;
        subR->_parent = nullptr;
    } else {
        if (parent == pParent->_left) {
            pParent->_left = subR;
        } else {
            pParent->_right = subR;
        }
        subR->_parent = pParent;
    }
}

void RBTree::RotateR(Node* parent) {
    Node* subL = parent->_left;
    Node* subLR = subL->_right;
    parent->_left = subLR;
    if (subLR) {
        subLR->_parent = parent;
    }
    Node* pParent = parent->_parent;
    subL->_right = parent;
    parent->_parent = subL;
    if (parent == _root) {
        _root = subL;
        subL->_parent = nullptr;
    } else {
        if (pParent->_left == parent) {
            pParent->_left = subL;
        } else {
            pParent->_right = subL;
        }
        subL->_parent = pParent;
    }
}

bool RBTree::rb_insert(const std::string &key, const std::string &value) {
    if (_root == nullptr) {
        _root = new Node(key, value);
        _root->_color = Node::BLACK;
        return true;
    }
    
    Node* parent = nullptr;
    Node* cur = _root;
    
    while (cur) {
#if USE_MEMORY_POOL_IN_RBTREE
        if (key < std::string(cur->key)) {
#else
        if (key < cur->key) {
#endif
            parent = cur;
            cur = cur->_left;
        }
#if USE_MEMORY_POOL_IN_RBTREE
        else if (key > std::string(cur->key)) {
#else
        else if (key > cur->key) {
#endif
            parent = cur;
            cur = cur->_right;
        }
        else {
            return false;
        }
    }
    
    cur = new Node(key, value);
    cur->_color = Node::RED;
    
#if USE_MEMORY_POOL_IN_RBTREE
    if (key < std::string(parent->key)) {
#else
    if (key < parent->key) {
#endif
        parent->_left = cur;
    } else {
        parent->_right = cur;
    }
    cur->_parent = parent;
    
    while (parent && parent->_color == Node::RED) {
        Node* grandfather = parent->_parent;
        if (parent == grandfather->_left) {
            Node* uncle = grandfather->_right;
            if (uncle && uncle->_color == Node::RED) {
                parent->_color = Node::BLACK;
                uncle->_color = Node::BLACK;
                grandfather->_color = Node::RED;
                cur = grandfather;
                parent = cur->_parent;
            } else {
                if (cur == parent->_left) {
                    RBTree::RotateR(grandfather);
                    parent->_color = Node::BLACK;
                    grandfather->_color = Node::RED;
                } else {
                    RBTree::RotateL(parent);
                    RBTree::RotateR(grandfather);
                    cur->_color = Node::BLACK;
                    grandfather->_color = Node::RED;
                }
                break;
            }
        } else {
            Node* uncle = grandfather->_left;
            if (uncle && uncle->_color == Node::RED) {
                parent->_color = Node::BLACK;
                uncle->_color = Node::BLACK;
                grandfather->_color = Node::RED;
                cur = grandfather;
                parent = cur->_parent;
            } else {
                if (cur == parent->_right) {
                    RBTree::RotateL(grandfather);
                    parent->_color = Node::BLACK;
                    grandfather->_color = Node::RED;
                } else {
                    RBTree::RotateR(parent);
                    RotateL(grandfather);
                    cur->_color = Node::BLACK;
                    grandfather->_color = Node::RED;
                }
                break;
            }
        }
    }
    _root->_color = Node::BLACK;
    return true;
}

bool RBTree::rb_search(const std::string &key, std::string &value) {
    Node* cur = _root;
    while (cur) {
#if USE_MEMORY_POOL_IN_RBTREE
        if (std::string(cur->key) < key) {
#else
        if (cur->key < key) {
#endif
            cur = cur->_right;
        }
#if USE_MEMORY_POOL_IN_RBTREE
        else if (std::string(cur->key) > key) {
#else
        else if (cur->key > key) {
#endif
            cur = cur->_left;
        }
        else {
#if USE_MEMORY_POOL_IN_RBTREE
            value = std::string(cur->value.begin(), cur->value.end());
#else
            value = cur->value;
#endif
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
#if USE_MEMORY_POOL_IN_RBTREE
    std::cout << std::string(root->key) << ":" << std::string(root->value) << " ";
#else
    std::cout << root->key << ":" << root->value << " ";
#endif
    _InOrder(root->_right);
}

int RBTree::_Height(Node *root) {
    if (root == nullptr) {
        return 0;
    }
    int leftH = _Height(root->_left);
    int rightH = _Height(root->_right);
    return std::max(leftH, rightH) + 1;
}

int RBTree::_size(Node *root) const {
    if (root == nullptr) {
        return 0;
    }
    return _size(root->_left) + _size(root->_right) + 1;
}

bool RBTree::isBalance() {
    if (_root == nullptr) {
        return true;
    }
    if (_root->_color == Node::RED) {
        return false;
    }
    int refNum = 0;
    Node* cur = _root;
    while (cur) {
        if (cur->_color == Node::BLACK) refNum++;
        cur = cur->_left;
    }
    return RBCheck(_root, 0, refNum);
}

bool RBTree::RBCheck(Node *root, int blackNum, const int refNum) {
    if (root == nullptr) {
        if (blackNum != refNum) {
            std::cout << "RBTREE ERROR: BLACKNUM NOT SAME" << std::endl;
            return false;
        }
        return true;
    }
    if (root->_color == Node::RED && root->_parent->_color == Node::RED) {
#if USE_MEMORY_POOL_IN_RBTREE
        std::cout << "ERROR NODE " << std::string(root->key) << " There are consecutive red nodes" << std::endl;
#else
        std::cout << "ERROR NODE " << root->key << " There are consecutive red nodes" << std::endl;
#endif
        return false;
    }
    if (root->_color == Node::BLACK) {
        blackNum++;
    }
    return RBCheck(root->_left, blackNum, refNum) && 
           RBCheck(root->_right, blackNum, refNum);
}

RBTree::Node* RBTree::findMin(Node* node) {
    while (node->_left != nullptr) {
        node = node->_left;
    }
    return node;
}

RBTree::Node* RBTree::findMax(Node* node) {
    while (node->_right != nullptr) {
        node = node->_right;
    }
    return node;
}

void RBTree::transplant(Node* u, Node* v) {
    if (u->_parent == nullptr) {
        _root = v;
    } else if (u == u->_parent->_left) {
        u->_parent->_left = v;
    } else {
        u->_parent->_right = v;
    }
    if (v != nullptr) {
        v->_parent = u->_parent;
    }
}

bool RBTree::rb_remove(const std::string& key) {
    Node* z = _root;
    while (z != nullptr) {
#if USE_MEMORY_POOL_IN_RBTREE
        if (key < std::string(z->key)) {
#else
        if (key < z->key) {
#endif
            z = z->_left;
        }
#if USE_MEMORY_POOL_IN_RBTREE
        else if (key > std::string(z->key)) {
#else
        else if (key > z->key) {
#endif
            z = z->_right;
        } else {
            break;
        }
    }
    
    if (z == nullptr) {
        return false;
    }
    
    Node* y = z;
    Node* x = nullptr;
    Node::Color y_original_color = y->_color;
    
    if (z->_left == nullptr) {
        x = z->_right;
        transplant(z, z->_right);
    } else if (z->_right == nullptr) {
        x = z->_left;
        transplant(z, z->_left);
    } else {
        y = findMin(z->_right);
        y_original_color = y->_color;
        x = y->_right;
        
        if (y->_parent == z) {
            if (x != nullptr) {
                x->_parent = y;
            }
        } else {
            transplant(y, y->_right);
            y->_right = z->_right;
            y->_right->_parent = y;
        }
        
        transplant(z, y);
        y->_left = z->_left;
        y->_left->_parent = y;
        y->_color = z->_color;
    }
    
    if (y_original_color == Node::BLACK) {
        fixDelete(x);
    }
    
    delete z;
    return true;
}

void RBTree::fixDelete(Node* x) {
    while (x != _root && (x == nullptr || x->_color == Node::BLACK)) {
        if (x != nullptr && x == x->_parent->_left) {
            Node* w = x->_parent->_right;
            if (w->_color == Node::RED) {
                w->_color = Node::BLACK;
                x->_parent->_color = Node::RED;
                RotateL(x->_parent);
                w = x->_parent->_right;
            }
            if ((w->_left == nullptr || w->_left->_color == Node::BLACK) &&
                (w->_right == nullptr || w->_right->_color == Node::BLACK)) {
                w->_color = Node::RED;
                x = x->_parent;
            } else {
                if (w->_right == nullptr || w->_right->_color == Node::BLACK) {
                    if (w->_left) w->_left->_color = Node::BLACK;
                    w->_color = Node::RED;
                    RotateR(w);
                    w = x->_parent->_right;
                }
                w->_color = x->_parent->_color;
                x->_parent->_color = Node::BLACK;
                if (w->_right) w->_right->_color = Node::BLACK;
                RotateL(x->_parent);
                x = _root;
            }
        } else {
            if (x == nullptr) break;
            Node* w = x->_parent->_left;
            if (w->_color == Node::RED) {
                w->_color = Node::BLACK;
                x->_parent->_color = Node::RED;
                RotateR(x->_parent);
                w = x->_parent->_left;
            }
            if ((w->_right == nullptr || w->_right->_color == Node::BLACK) &&
                (w->_left == nullptr || w->_left->_color == Node::BLACK)) {
                w->_color = Node::RED;
                x = x->_parent;
            } else {
                if (w->_left == nullptr || w->_left->_color == Node::BLACK) {
                    if (w->_right) w->_right->_color = Node::BLACK;
                    w->_color = Node::RED;
                    RotateL(w);
                    w = x->_parent->_left;
                }
                w->_color = x->_parent->_color;
                x->_parent->_color = Node::BLACK;
                if (w->_left) w->_left->_color = Node::BLACK;
                RotateR(x->_parent);
                x = _root;
            }
        }
    }
    if (x) x->_color = Node::BLACK;
}

void RBTree::getAll(std::vector<std::pair<std::string, std::string>>& result) const {
    result.clear();
    getAllHelper(_root, result);
}

void RBTree::getAllHelper(Node* root, std::vector<std::pair<std::string, std::string>>& result) const {
    if (root == nullptr) {
        return;
    }
    getAllHelper(root->_left, result);
#if USE_MEMORY_POOL_IN_RBTREE
    result.push_back(std::make_pair(
        std::string(root->key.begin(), root->key.end()),
        std::string(root->value.begin(), root->value.end())
    ));
#else
    result.push_back(std::make_pair(root->key, root->value));
#endif
    getAllHelper(root->_right, result);
}

void RBTree::rangeGet(const std::string& startKey, const std::string& endKey, 
                      std::vector<std::pair<std::string, std::string>>& result) const {
    result.clear();
    rangeGetHelper(_root, startKey, endKey, result);
}

void RBTree::rangeGetHelper(Node* root, const std::string& startKey, const std::string& endKey,
                            std::vector<std::pair<std::string, std::string>>& result) const {
    if (root == nullptr) {
        return;
    }
    
#if USE_MEMORY_POOL_IN_RBTREE
    std::string rootKey(root->key.begin(), root->key.end());
#else
    const std::string& rootKey = root->key;
#endif
    
    if (startKey < rootKey) {
        rangeGetHelper(root->_left, startKey, endKey, result);
    }
    
    if (startKey <= rootKey && rootKey <= endKey) {
#if USE_MEMORY_POOL_IN_RBTREE
        result.push_back(std::make_pair(
            std::string(root->key.begin(), root->key.end()),
            std::string(root->value.begin(), root->value.end())
        ));
#else
        result.push_back(std::make_pair(root->key, root->value));
#endif
    }
    
    if (rootKey < endKey) {
        rangeGetHelper(root->_right, startKey, endKey, result);
    }
}

void RBTree::clear() {
    Destory(_root);
    _root = nullptr;
}
