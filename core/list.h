#ifndef _BAMBLOO_COMMON_LIST_H_
#define _BAMBLOO_COMMON_LIST_H_

#define container_of(ptr, type, member) ({  \
  (type *)( (char *)(ptr) - offsetof(type,member) );})

typedef struct blist_node {
  struct blist_node *prev, *next;
} blist_node_t;

typedef struct blist {
  blist_node_t head;
} blist_t;

static void blist_init(blist_t *list) {
  list->head.next = &list->head;
  list->head.prev = &list->head;
}

static void blist_insert_between(
  blist_node_t *prev,
  blist_node_t *next,
  blist_node_t *node) {
    next->prev = node;
    node->next = next;
    node->prev = prev;
    prev->next = node;
}

//static void blist_insert_head(blist_t *list, blist_node_t *node) {
//  blist_insert_between(&list->head, list->head.next, node);
//}

static void blist_insert_tail(blist_t *list, blist_node_t *node) {
  blist_insert_between(list->head.prev, &list->head, node);
}

static void blist_remove_between(blist_node_t *prev, blist_node_t *next) {
  next->prev = prev;
  prev->next = next;
}

static void blist_remove(blist_node_t *node) {
  blist_remove_between(node->prev, node->next);
}

#endif