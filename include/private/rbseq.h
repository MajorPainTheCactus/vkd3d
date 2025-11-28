/*
 * Variant of red-black search tree (rbtree.h), where every node stores the
 * count of nodes under it.
 * This allows to store a sequence of elements and access them by their index
 * instead of comparing keys.
 *
 * Copyright 2009 Henri Verbeet
 * Copyright 2009 Andrew Riedi
 * Copyright 2016 Jacek Caban for CodeWeavers
 * Copyright 2025 Francisco Casas for CodeWeavers
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA 02110-1301, USA
 */

#ifndef __WINE_WINE_RBSEQ_H
#define __WINE_WINE_RBSEQ_H

#define RBSEQ_ENTRY_VALUE(element, type, field) \
    ((type *)((char *)(element) - offsetof(type, field)))

struct rbseq_entry
{
    struct rbseq_entry *parent;
    struct rbseq_entry *left;
    struct rbseq_entry *right;
    unsigned int count;
    unsigned int flags;
};

struct rbseq_tree
{
    struct rbseq_entry *root;
};

typedef void (rbseq_traverse_func)(struct rbseq_entry *entry, void *context);

#define RBSEQ_FLAG_RED             0x1

static inline int rbseq_is_red(struct rbseq_entry *entry)
{
    return entry && (entry->flags & RBSEQ_FLAG_RED);
}

static inline void rbseq_recompute_count(struct rbseq_entry *e)
{
    if (!e->count)
        return;

    e->count = 1;
    if (e->left)
        e->count += e->left->count;
    if (e->right)
        e->count += e->right->count;
}

static inline void rbseq_rotate_left(struct rbseq_tree *tree, struct rbseq_entry *e)
{
    struct rbseq_entry *right = e->right;

    if (!e->parent)
        tree->root = right;
    else if (e->parent->left == e)
        e->parent->left = right;
    else
        e->parent->right = right;

    e->right = right->left;
    if (e->right) e->right->parent = e;
    right->left = e;
    right->parent = e->parent;
    e->parent = right;

    rbseq_recompute_count(e);
    rbseq_recompute_count(right);
}

static inline void rbseq_rotate_right(struct rbseq_tree *tree, struct rbseq_entry *e)
{
    struct rbseq_entry *left = e->left;

    if (!e->parent)
        tree->root = left;
    else if (e->parent->left == e)
        e->parent->left = left;
    else
        e->parent->right = left;

    e->left = left->right;
    if (e->left) e->left->parent = e;
    left->right = e;
    left->parent = e->parent;
    e->parent = left;

    rbseq_recompute_count(e);
    rbseq_recompute_count(left);
}

static inline void rbseq_flip_color(struct rbseq_entry *entry)
{
    entry->flags ^= RBSEQ_FLAG_RED;
    entry->left->flags ^= RBSEQ_FLAG_RED;
    entry->right->flags ^= RBSEQ_FLAG_RED;
}

static inline struct rbseq_entry *rbseq_head(struct rbseq_entry *iter)
{
    if (!iter) return NULL;
    while (iter->left) iter = iter->left;
    return iter;
}

static inline struct rbseq_entry *rbseq_last(struct rbseq_entry *iter)
{
    if (!iter) return NULL;
    while (iter->right) iter = iter->right;
    return iter;
}

static inline struct rbseq_entry *rbseq_next(struct rbseq_entry *iter)
{
    if (iter->right) return rbseq_head(iter->right);
    while (iter->parent && iter->parent->right == iter) iter = iter->parent;
    return iter->parent;
}

static inline struct rbseq_entry *rbseq_prev(struct rbseq_entry *iter)
{
    if (iter->left) return rbseq_last(iter->left);
    while (iter->parent && iter->parent->left == iter) iter = iter->parent;
    return iter->parent;
}

static inline struct rbseq_entry *rbseq_postorder_head(struct rbseq_entry *iter)
{
    if (!iter) return NULL;

    for (;;) {
        while (iter->left) iter = iter->left;
        if (!iter->right) return iter;
        iter = iter->right;
    }
}

static inline struct rbseq_entry *rbseq_postorder_next(struct rbseq_entry *iter)
{
    if (!iter->parent) return NULL;
    if (iter == iter->parent->right || !iter->parent->right) return iter->parent;
    return rbseq_postorder_head(iter->parent->right);
}

static inline void rbseq_postorder(struct rbseq_tree *tree, rbseq_traverse_func *callback, void *context)
{
    struct rbseq_entry *entry = rbseq_postorder_head(tree->root);
    struct rbseq_entry *next;

    while (entry)
    {
        next = rbseq_postorder_next(entry);
        callback(entry, context);
        entry = next;
    }
}

static inline void rbseq_init(struct rbseq_tree *tree)
{
    tree->root = NULL;
}

static inline void rbseq_for_each_entry(struct rbseq_tree *tree, rbseq_traverse_func *callback, void *context)
{
    struct rbseq_entry *entry = rbseq_head(tree->root);

    while (entry)
    {
        callback(entry, context);
        entry = rbseq_next(entry);
    }
}

static inline void rbseq_clear(struct rbseq_tree *tree, rbseq_traverse_func *callback, void *context)
{
    /* Note that we use postorder here because the callback will likely free the entry. */
    if (callback) rbseq_postorder(tree, callback, context);
    tree->root = NULL;
}

static inline void rbseq_destroy(struct rbseq_tree *tree, rbseq_traverse_func *callback, void *context)
{
    rbseq_clear(tree, callback, context);
}

static inline struct rbseq_entry *rbseq_entry_get_at(struct rbseq_entry *entry, unsigned int i)
{
    unsigned int left_count;

    if (!entry)
        return NULL;

    left_count = entry->left ? entry->left->count : 0;

    if (i < left_count)
        return rbseq_entry_get_at(entry->left, i);
    else if (i == left_count)
        return entry;
    else
        return rbseq_entry_get_at(entry->right, i - left_count - 1);
}

static inline struct rbseq_entry *rbseq_get_at(const struct rbseq_tree *tree, unsigned int i)
{
    return rbseq_entry_get_at(tree->root, i);
}

static inline int rbseq_put_at(struct rbseq_tree *tree, unsigned int i, struct rbseq_entry *entry)
{
    struct rbseq_entry **iter = &tree->root, *parent = tree->root;
    unsigned int left_count;

    while (*iter)
    {
        parent = *iter;
        left_count = parent->left ? parent->left->count : 0;
        if (i <= left_count)
        {
            iter = &parent->left;
        }
        else
        {
            iter = &parent->right;
            i -= left_count + 1;
        }
        ++parent->count;
    }

    entry->flags = RBSEQ_FLAG_RED;
    entry->count = 1;
    entry->parent = parent;
    entry->left = NULL;
    entry->right = NULL;
    *iter = entry;

    while (rbseq_is_red(entry->parent))
    {
        if (entry->parent == entry->parent->parent->left)
        {
            if (rbseq_is_red(entry->parent->parent->right))
            {
                rbseq_flip_color(entry->parent->parent);
                entry = entry->parent->parent;
            }
            else
            {
                if (entry == entry->parent->right)
                {
                    entry = entry->parent;
                    rbseq_rotate_left(tree, entry);
                }
                entry->parent->flags &= ~RBSEQ_FLAG_RED;
                entry->parent->parent->flags |= RBSEQ_FLAG_RED;
                rbseq_rotate_right(tree, entry->parent->parent);
            }
        }
        else
        {
            if (rbseq_is_red(entry->parent->parent->left))
            {
                rbseq_flip_color(entry->parent->parent);
                entry = entry->parent->parent;
            }
            else
            {
                if (entry == entry->parent->left)
                {
                    entry = entry->parent;
                    rbseq_rotate_right(tree, entry);
                }
                entry->parent->flags &= ~RBSEQ_FLAG_RED;
                entry->parent->parent->flags |= RBSEQ_FLAG_RED;
                rbseq_rotate_left(tree, entry->parent->parent);
            }
        }
    }

    tree->root->flags &= ~RBSEQ_FLAG_RED;

    return 0;
}

static inline void rbseq_remove(struct rbseq_tree *tree, struct rbseq_entry *entry)
{
    struct rbseq_entry *iter, *child, *parent, *w;
    int need_fixup;

    if (entry->right && entry->left)
        for(iter = entry->right; iter->left; iter = iter->left);
    else
        iter = entry;

    child = iter->left ? iter->left : iter->right;

    if (!iter->parent)
        tree->root = child;
    else if (iter == iter->parent->left)
        iter->parent->left = child;
    else
        iter->parent->right = child;

    if (child) child->parent = iter->parent;
    parent = iter->parent;

    need_fixup = !rbseq_is_red(iter);

    if (entry != iter)
    {
        *iter = *entry;
        if (!iter->parent)
            tree->root = iter;
        else if (entry == iter->parent->left)
            iter->parent->left = iter;
        else
            iter->parent->right = iter;

        if (iter->right) iter->right->parent = iter;
        if (iter->left)  iter->left->parent = iter;
        if (parent == entry) parent = iter;
    }

    iter = parent;
    while (iter)
    {
        --iter->count;
        iter = iter->parent;
    }

    if (need_fixup)
    {
        while (parent && !rbseq_is_red(child))
        {
            if (child == parent->left)
            {
                w = parent->right;
                if (rbseq_is_red(w))
                {
                    w->flags &= ~RBSEQ_FLAG_RED;
                    parent->flags |= RBSEQ_FLAG_RED;
                    rbseq_rotate_left(tree, parent);
                    w = parent->right;
                }
                if (rbseq_is_red(w->left) || rbseq_is_red(w->right))
                {
                    if (!rbseq_is_red(w->right))
                    {
                        w->left->flags &= ~RBSEQ_FLAG_RED;
                        w->flags |= RBSEQ_FLAG_RED;
                        rbseq_rotate_right(tree, w);
                        w = parent->right;
                    }
                    w->flags = (w->flags & ~RBSEQ_FLAG_RED) | (parent->flags & RBSEQ_FLAG_RED);
                    parent->flags &= ~RBSEQ_FLAG_RED;
                    if (w->right)
                        w->right->flags &= ~RBSEQ_FLAG_RED;
                    rbseq_rotate_left(tree, parent);
                    child = NULL;
                    break;
                }
            }
            else
            {
                w = parent->left;
                if (rbseq_is_red(w))
                {
                    w->flags &= ~RBSEQ_FLAG_RED;
                    parent->flags |= RBSEQ_FLAG_RED;
                    rbseq_rotate_right(tree, parent);
                    w = parent->left;
                }
                if (rbseq_is_red(w->left) || rbseq_is_red(w->right))
                {
                    if (!rbseq_is_red(w->left))
                    {
                        w->right->flags &= ~RBSEQ_FLAG_RED;
                        w->flags |= RBSEQ_FLAG_RED;
                        rbseq_rotate_left(tree, w);
                        w = parent->left;
                    }
                    w->flags = (w->flags & ~RBSEQ_FLAG_RED) | (parent->flags & RBSEQ_FLAG_RED);
                    parent->flags &= ~RBSEQ_FLAG_RED;
                    if (w->left)
                        w->left->flags &= ~RBSEQ_FLAG_RED;
                    rbseq_rotate_right(tree, parent);
                    child = NULL;
                    break;
                }
            }
            w->flags |= RBSEQ_FLAG_RED;
            child = parent;
            parent = child->parent;
        }
        if (child) child->flags &= ~RBSEQ_FLAG_RED;
    }

    if (tree->root) tree->root->flags &= ~RBSEQ_FLAG_RED;
}

static inline struct rbseq_entry *rbseq_remove_at(struct rbseq_tree *tree, unsigned int i)
{
    struct rbseq_entry *entry = rbseq_get_at(tree, i);
    if (entry) rbseq_remove(tree, entry);
    return entry;
}

static inline unsigned int rbseq_get_count(const struct rbseq_tree *tree)
{
    if (!tree->root)
        return 0;
    return tree->root->count;
}

static inline unsigned int rbseq_entry_get_index(const struct rbseq_entry *entry)
{
    const struct rbseq_entry *iter = entry;
    unsigned int left_count = 0;

    if (iter->left)
        left_count += iter->left->count;

    while (iter->parent)
    {
        if (iter->parent->right == iter)
        {
            left_count += 1;
            left_count += (iter->parent->left)? iter->parent->left->count : 0;
        }
        iter = iter->parent;
    }
    return left_count;
}

#endif  /* __WINE_WINE_RBSEQ_H */
