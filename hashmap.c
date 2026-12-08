#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef NEW_HASH
#define NEW_HASH
#endif

typedef struct Entry {
  char *key;
  void *data;
  struct Entry *next;
} Entry;

typedef struct HashMap {
  size_t key_space;
  Entry **buckets;
  unsigned int (*hash_function)(char *key);
} HashMap;

typedef void *(*ResolveCollisionCallback)(void *old_data, void *new_data);
typedef void (*DestroyDataCallback)(void *data);

unsigned int hash(char *key) {
  unsigned int hash_sum = 0;
  for (int i = 0; key[i] != '\0'; i++)
    hash_sum += (unsigned char)key[i];

  return hash_sum;
}

HashMap *create_hashmap(size_t key_space) {
  HashMap *map = malloc(sizeof(HashMap));
  if (map == NULL)
    return NULL;
  map->key_space = key_space;
  map->hash_function = hash;
  map->buckets = calloc(key_space, sizeof(Entry *));
  if (map->buckets == NULL) {
    free(map);
    return NULL;
  }
  return map;
}

void *get_data(HashMap *hm, char *key) {
  size_t index = hm->hash_function(key) % hm->key_space;
  Entry *current = hm->buckets[index];

  while (current) {
    if (strcmp(current->key, key) == 0) {
      return current->data;
    } else
      current = current->next;
  }
  return NULL;
}

void insert_data(HashMap *hm, char *key, void *data,
                 ResolveCollisionCallback resolve_collision) {
  size_t index = hm->hash_function(key) % hm->key_space;

  Entry *current = hm->buckets[index];

  while (current) {
    if (strcmp(current->key, key) == 0) {
      current->data = resolve_collision(current->data, data);
      return;
    } else {
      current = current->next;
    }
  }
  Entry *entry = malloc(sizeof(Entry));
  if (entry == NULL)
    return;

  entry->key = malloc(strlen(key) + 1);
  if (entry->key == NULL) {
    free(entry);
    return;
  }

  strcpy(entry->key, key);
  entry->data = data;
  entry->next = hm->buckets[index];
  hm->buckets[index] = entry;
}

void iterate(HashMap *hm, void (*callback)(char *key, void *data)) {
  for (size_t i = 0; i < hm->key_space; i++) {
    Entry *current = hm->buckets[i];
    while (current) {
      callback(current->key, current->data);
      current = current->next;
    }
  }
}

void remove_data(HashMap *hm, char *key, DestroyDataCallback destroy_data) {
  size_t index = hm->hash_function(key) % hm->key_space;
  Entry *current = hm->buckets[index];
  Entry *previous = NULL;
  while (current) {
    if (strcmp(current->key, key) == 0) {
      // if (strcmp(previous->key, NULL) == 0)
      if (previous == NULL) {
        hm->buckets[index] = current->next;
      } else {
        previous->next = current->next;
      }
      // previous->next = current->key;
      // destroy_data(current_data)
      if (destroy_data != NULL)
        destroy_data(current->data);

      free(current->key);
      free(current);
      return;
    } else {
      previous = current;
      current = current->next;
    }
  }
}

void delete_hashmap(HashMap *hm, DestroyDataCallback destroy_data) {
  for (size_t i = 0; i < hm->key_space; i++) {
    Entry *current = hm->buckets[i];
    while (current) {
      Entry *next = current->next;
      if (destroy_data != NULL)
        destroy_data(current->data);
      free(current->key);
      free(current);
      current = next;
    }
  }
  free(hm->buckets);
  free(hm);
}

void set_hash_function(HashMap *hm, unsigned int (*hash_function)(char *key)) {
  Entry **new_buckets = calloc(hm->key_space, sizeof(Entry *));
  if (new_buckets == NULL)
    return;

  for (size_t i = 0; i < hm->key_space; i++) {
    Entry *current = hm->buckets[i];

    while (current != NULL) {
      Entry *next = current->next;

      size_t index = hash_function(current->key) % hm->key_space;

      current->next = new_buckets[index];
      new_buckets[index] = current;

      current = next;
    }
  }

  free(hm->buckets);
  hm->buckets = new_buckets;
  hm->hash_function = hash_function;
}
