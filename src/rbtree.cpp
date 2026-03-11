#include "./../include/rbtree.h"
#include <shared_mutex>
#include <string>
#include <iostream>
#include <mutex>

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
  // 拷贝当前节点
  Node *newnode = new Node(root->key, root->value);
  newnode->_color = root->_color;
  newnode->_parent = nullptr; // 新节点父节点先置空
  // 递归拷贝左右子树
  newnode->_left = copy(root->_left);
  newnode->_right = copy(root->_right);
  // 维护子节点的父指针
  if (newnode->_left) {
    newnode->_left->_parent = newnode;
  }
  if (newnode->_right) {
    newnode->_right->_parent = newnode;
  }
  return newnode;
}
// 旋转
void RBTree::RotateL(Node* parent){
    Node* subR = parent->_right;
    Node* subRL = subR->_left;
    parent->_right = subRL;
    if (subRL) {
        subRL->_parent = parent;
    }
    Node* pParent = parent->_parent;
    subR->_left = parent;
    parent->_parent = subR;
    if (pParent== nullptr) {
        _root = subR;
        subR->_parent = nullptr;
    }else {
        if (parent == pParent->_left) {
            pParent->_left = subR;
        }else {
            pParent->_right = subR;
        }
        subR->_parent = pParent;
    }
}
void RBTree::RotateR(Node* parent){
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
    }else {
        if (pParent->_left == parent) {
            pParent->_left = subL;
        }else {
            pParent->_right = subL;
        }
        subL->_parent = pParent;
    }
}
bool RBTree::rb_insert(const std::string &key, const std::string &value) {
    // 1. 空树插入根节点
    if (_root == nullptr){
        _root = new Node(key, value);
        _root->_color = Node::BLACK;
        return true;
    }
    // 2. 按二叉搜索树规则查找插入位置
    Node* parent = nullptr;
    Node* cur = _root;
    while (cur) {
        if (key < cur->key) {
            parent = cur;
            cur = cur->_left;
        }
        else if (key > cur->key) {
            parent = cur;
            cur = cur->_right;
        }
        else {
            // 键值已存在
            return false;
        }
    }
    // 插入新节点（红色）
    cur = new Node(key, value);
    cur->_color = Node::RED;
    if (key < parent->key) {
        parent->_left = cur;
    }
    else {
        parent->_right = cur;
    }
    cur->_parent = parent;
    // 平衡调整
    while (parent && parent->_color == Node::RED) {
        Node* grandfather = parent->_parent; // 祖父节点存在
        if (parent == grandfather->_left) { // 父是祖父的左子节点
            Node* uncle = grandfather->_right; // 叔叔节点
            // 场景1：叔叔节点存在且为红->变色
            if (uncle && uncle->_color == Node::RED) {
                parent->_color = Node::BLACK;
                uncle->_color = Node::BLACK;
                grandfather->_color = Node::RED;
                // 继续向上检查
                cur = grandfather;
                parent = cur->_parent;
            }else {
                // 场景2、3：叔叔节点不存在或为黑->旋转+变色
                if (cur == parent->_left) { // 场景2：cur是parent的左子节点->右单旋
                    RBTree::RotateR(grandfather);
                    parent->_color = Node::BLACK;
                    grandfather->_color = Node::RED;
                }else { // 场景3：cur是parent的右子节点->双旋（左旋parent+右旋grandfather）
                    RBTree::RotateL(parent);
                    RBTree::RotateR(grandfather);
                    cur->_color = Node::BLACK;
                    grandfather->_color = Node::RED;
                }
                break; // 旋转后已平衡，无需向上
            }
        }else { // 父是祖父的右子节点
            Node* uncle = grandfather->_left;
            if (uncle && uncle->_color == Node::RED) {    // 场景1：变色
                parent->_color = Node::BLACK;
                uncle->_color = Node::BLACK;
                grandfather->_color = Node::RED;
                cur = grandfather;
                parent = cur->_parent;
            }else { // 场景2、3：旋转+变色
                if (cur == parent->_right) {
                    RBTree::RotateL(grandfather);
                    parent->_color = Node::BLACK;
                    grandfather->_color = Node::RED;
                }else { // 场景3：双旋（右旋parent+左旋grandfather）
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
// 查找
bool RBTree::rb_search(const std::string &key, std::string &value) {
    Node* cur = _root;
    while (cur) {
        if (cur->key < key) {
            cur = cur->_right;
        }else if (cur->key > key) {
            cur = cur->_left;
        }
        else {
            value = cur->value; // 将找到的值赋值给value参数
            return true;
        }
    }
    return false;
}
// 中序遍历，验证红黑树的有序性
void RBTree::_InOrder(Node *root) {
    if (root == nullptr) {
        return;
    }
    _InOrder(root->_left);
    std::cout << root->key <<  ":" << root->value << " ";
    _InOrder(root->_right);
}
// 高度
int RBTree::_Height(Node *root) {
    if (root == nullptr) {
        return 0;
    }
    int leftH = _Height(root->_left);
    int rightH = _Height(root->_right);
    return std::max(leftH, rightH) + 1;
}
// 节点数
int RBTree::_size(Node *root) const {
    if (root == nullptr) {
        return 0;
    }
    return _size(root->_left) + _size(root->_right) + 1;
}
// 平衡校验
bool RBTree::isBalance() {
    if (_root == nullptr) {
        return true;
    }
    if (_root->_color == Node::RED) {
        return false;
    }
    // 计算最左路径的黑色节点数
    int refNum = 0;
    Node* cur = _root;
    while (cur) {
        if (cur->_color == Node::BLACK) refNum++;
        cur = cur->_left;
    }
    // 递归校验所有路径
    return RBCheck(_root, 0, refNum);
}

bool RBTree::RBCheck(Node *root, int blackNum, const int refNum) {
    if (root == nullptr) {
        // 一条路径结束
        if (blackNum != refNum) {
            std::cout << "RBTREE ERRPR : BLACKNUM NOT SAME" <<std::endl;
            return false;
        }
        return true;
    }
    // 校验规则3：无连续红色节点
    if (root->_color == Node::RED && root->_parent->_color == Node::RED) {
        std::cout << "ERROR NODE" << root->key << "There are consecutive red nodes" << std::endl;
        return false;
    }
    // 计算黑色节点数
    if (root->_color == Node::BLACK) {
        blackNum++;
    }
    return RBCheck(root->_left, blackNum, refNum) && 
           RBCheck(root->_right, blackNum, refNum);
}

// 查找最小节点（用于找后继）
RBTree::Node* RBTree::findMin(Node* node) {
    while (node->_left != nullptr) {
        node = node->_left;
    }
    return node;
}

// 查找最大节点（用于找前驱）
RBTree::Node* RBTree::findMax(Node* node) {
    while (node->_right != nullptr) {
        node = node->_right;
    }
    return node;
}

// 辅助函数：替换节点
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

// 删除操作
bool RBTree::rb_remove(const std::string& key) {
    // 1. 查找要删除的节点
    Node* z = _root;
    while (z != nullptr) {
        if (key < z->key) {
            z = z->_left;
        } else if (key > z->key) {
            z = z->_right;
        } else {
            break; // 找到节点
        }
    }
    
    if (z == nullptr) {
        return false; // 节点不存在
    }
    
    Node* y = z; // 要删除的节点或其替代节点
    Node* x = nullptr; // y的子节点
    Node::Color y_original_color = y->_color;
    
    // 2. 处理删除情况
    if (z->_left == nullptr) {
        // 情况1：左子为空，右子作为替代
        x = z->_right;
        transplant(z, z->_right);
    } else if (z->_right == nullptr) {
        // 情况2：右子为空，左子作为替代
        x = z->_left;
        transplant(z, z->_left);
    } else {
        // 情况3：左右子都不为空，找后继
        y = findMin(z->_right);
        y_original_color = y->_color;
        x = y->_right;
        
        if (y->_parent == z) {
            // 后继是z的直接右子
            if (x != nullptr) {
                x->_parent = y;
            }
        } else {
            // 后继不是z的直接右子
            transplant(y, y->_right);
            y->_right = z->_right;
            y->_right->_parent = y;
        }
        
        transplant(z, y);
        y->_left = z->_left;
        y->_left->_parent = y;
        y->_color = z->_color;
    }
    
    // 3. 如果删除的是黑色节点，需要调整
    if (y_original_color == Node::BLACK) {
        fixDelete(x);
    }
    
    delete z;
    return true;
}

// 删除后修复红黑树性质
void RBTree::fixDelete(Node* x) {
    while (x != _root && (x == nullptr || x->_color == Node::BLACK)) {
        if (x != nullptr && x == x->_parent->_left) {
            // x是左子
            Node* w = x->_parent->_right; // 兄弟节点
            
            // 情况1：兄弟是红色
            if (w->_color == Node::RED) {
                w->_color = Node::BLACK;
                x->_parent->_color = Node::RED;
                RotateL(x->_parent);
                w = x->_parent->_right;
            }
            
            // 情况2：兄弟的两个子都是黑色
            if ((w->_left == nullptr || w->_left->_color == Node::BLACK) && 
                (w->_right == nullptr || w->_right->_color == Node::BLACK)) {
                w->_color = Node::RED;
                x = x->_parent;
            } else {
                // 情况3：兄弟的左子是红色，右子是黑色
                if (w->_right == nullptr || w->_right->_color == Node::BLACK) {
                    if (w->_left != nullptr) {
                        w->_left->_color = Node::BLACK;
                    }
                    w->_color = Node::RED;
                    RotateR(w);
                    w = x->_parent->_right;
                }
                
                // 情况4：兄弟的右子是红色
                w->_color = x->_parent->_color;
                x->_parent->_color = Node::BLACK;
                if (w->_right != nullptr) {
                    w->_right->_color = Node::BLACK;
                }
                RotateL(x->_parent);
                x = _root; // 结束循环
            }
        } else {
            // x是右子（对称情况）
            Node* w = x != nullptr ? x->_parent->_left : _root->_left; // 兄弟节点
            
            // 情况1：兄弟是红色
            if (w->_color == Node::RED) {
                w->_color = Node::BLACK;
                x->_parent->_color = Node::RED;
                RotateR(x->_parent);
                w = x->_parent->_left;
            }
            
            // 情况2：兄弟的两个子都是黑色
            if ((w->_right == nullptr || w->_right->_color == Node::BLACK) && 
                (w->_left == nullptr || w->_left->_color == Node::BLACK)) {
                w->_color = Node::RED;
                x = x->_parent;
            } else {
                // 情况3：兄弟的右子是红色，左子是黑色
                if (w->_left == nullptr || w->_left->_color == Node::BLACK) {
                    if (w->_right != nullptr) {
                        w->_right->_color = Node::BLACK;
                    }
                    w->_color = Node::RED;
                    RotateL(w);
                    w = x->_parent->_left;
                }
                
                // 情况4：兄弟的左子是红色
                w->_color = x->_parent->_color;
                x->_parent->_color = Node::BLACK;
                if (w->_left != nullptr) {
                    w->_left->_color = Node::BLACK;
                }
                RotateR(x->_parent);
                x = _root; // 结束循环
            }
        }
    }
    
    if (x != nullptr) {
        x->_color = Node::BLACK;
    }
}

// 获取所有数据（公共接口）
void RBTree::getAll(std::vector<std::pair<std::string, std::string>>& result) const {
    result.clear();
    getAllHelper(_root, result);
}

// 获取所有数据的辅助函数（中序遍历）
void RBTree::getAllHelper(Node* root, std::vector<std::pair<std::string, std::string>>& result) const {
    if (root == nullptr) {
        return;
    }
    getAllHelper(root->_left, result);
    result.emplace_back(root->key, root->value);
    getAllHelper(root->_right, result);
}

// 范围查询（公共接口）
void RBTree::rangeGet(const std::string& startKey, const std::string& endKey,
                      std::vector<std::pair<std::string, std::string>>& result) const {
    result.clear();
    rangeGetHelper(_root, startKey, endKey, result);
}

// 范围查询的辅助函数（中序遍历）
void RBTree::rangeGetHelper(Node* root, const std::string& startKey, const std::string& endKey,
                            std::vector<std::pair<std::string, std::string>>& result) const {
    if (root == nullptr) {
        return;
    }
    // 如果当前节点的key大于startKey，遍历左子树
    if (root->key > startKey) {
        rangeGetHelper(root->_left, startKey, endKey, result);
    }
    // 检查当前节点是否在范围内
    if (root->key >= startKey && root->key < endKey) {
        result.emplace_back(root->key, root->value);
    }
    // 如果当前节点的key小于endKey，遍历右子树
    if (root->key < endKey) {
        rangeGetHelper(root->_right, startKey, endKey, result);
    }
}

// 清空所有数据
void RBTree::clear() {
    Destory(_root);
    _root = nullptr;
}