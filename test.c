/* Import test framework. */
#include "gest.h"
#include "gest-run.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Import student submission. */
#include "solution.c"

/* Helpers use only the public API; no HashMap layout is assumed. */
static void *hmtest_no_collision(void *old_data, void *new_data) {
    (void)old_data;
    (void)new_data;
    assert_fail("Different keys must not invoke the collision callback");
    return NULL;
}

static void *hmtest_keep_old(void *old_data, void *new_data) {
    (void)new_data;
    return old_data;
}

static void *hmtest_keep_new(void *old_data, void *new_data) {
    (void)old_data;
    return new_data;
}

static void *hmtest_expected_old;
static void *hmtest_expected_new;
static void *hmtest_resolved_data;
static int hmtest_resolve_calls;

static void *hmtest_resolve(void *old_data, void *new_data) {
    assert_ptr_equals(old_data, hmtest_expected_old);
    assert_ptr_equals(new_data, hmtest_expected_new);
    ++hmtest_resolve_calls;
    return hmtest_resolved_data;
}

typedef struct {
    char *key;
    void *data;
    int seen;
} HMTestEntry;

static HMTestEntry *hmtest_entries;
static int hmtest_entry_count;
static int hmtest_visit_count;

static void hmtest_visit(char *key, void *data) {
    assert_that(key != NULL);
    ++hmtest_visit_count;
    for (int i = 0; i < hmtest_entry_count; ++i) {
        if (strcmp(key, hmtest_entries[i].key) == 0) {
            assert_ptr_equals(data, hmtest_entries[i].data);
            assert_int_equals(++hmtest_entries[i].seen, 1);
            return;
        }
    }
    assert_fail("Iteration returned an unexpected key");
}

/* Compare the complete contents without assuming an iteration order. */
static void hmtest_expect_contents(HashMap *hm, HMTestEntry *entries, int count) {
    hmtest_entries = entries;
    hmtest_entry_count = count;
    hmtest_visit_count = 0;
    for (int i = 0; i < count; ++i) {
        entries[i].seen = 0;
    }
    iterate(hm, hmtest_visit);
    assert_int_equals(hmtest_visit_count, count);
    for (int i = 0; i < count; ++i) {
        assert_int_equals(entries[i].seen, 1);
    }
}

static void **hmtest_destroy_expected;
static int hmtest_destroy_count;
static int hmtest_destroy_calls;
static int hmtest_destroy_seen[128];

static void hmtest_prepare_destroy(void **data, int count) {
    assert_that(count >= 0 && count <= 128);
    hmtest_destroy_expected = data;
    hmtest_destroy_count = count;
    hmtest_destroy_calls = 0;
    memset(hmtest_destroy_seen, 0, sizeof(hmtest_destroy_seen));
}

/* Record callbacks without freeing data, allowing stack values in tests. */
static void hmtest_destroy(void *data) {
    for (int i = 0; i < hmtest_destroy_count; ++i) {
        if (!hmtest_destroy_seen[i] && data == hmtest_destroy_expected[i]) {
            hmtest_destroy_seen[i] = 1;
            ++hmtest_destroy_calls;
            return;
        }
    }
    assert_fail("Destructor received unexpected data or ran too many times");
}

static void hmtest_check_destroy(void) {
    assert_int_equals(hmtest_destroy_calls, hmtest_destroy_count);
    for (int i = 0; i < hmtest_destroy_count; ++i) {
        assert_int_equals(hmtest_destroy_seen[i], 1);
    }
}

/* Hashing: the result is an ASCII sum, not a bucket index. */
static void test_hash_ascii_sum(void) {
    assert_int_equals(hash(""), 0);
    assert_int_equals(hash("A"), 65);
    assert_int_equals(hash("AC"), 132);
    assert_int_equals(hash("abc"), 294);
    assert_int_equals(hash("aA0 !"), 275);
    assert_int_equals(hash("ab"), hash("ba"));
}

static void test_hash_stops_at_nul(void) {
    char key[] = {'A', 'C', '\0', 'Z', '\0'};
    assert_int_equals(hash(key), 132);
}

static void test_hash_long_key(void) {
    char key[4097];
    memset(key, 'z', sizeof(key) - 1);
    key[sizeof(key) - 1] = '\0';
    assert_that(hash(key) == 4096u * 122u);
}

static void test_new_map_is_empty(void) {
    HashMap *hm = create_hashmap(257);
    assert_that(hm != NULL);
    assert_ptr_equals(get_data(hm, ""), NULL);
    for (int i = 1; i < 127; ++i) {
        char key[] = {(char)i, '\0'};
        assert_ptr_equals(get_data(hm, key), NULL);
    }
    hmtest_expect_contents(hm, NULL, 0);
    hmtest_prepare_destroy(NULL, 0);
    delete_hashmap(hm, hmtest_destroy);
    hmtest_check_destroy();
}

static void test_insert_preserves_data_pointer(void) {
    HashMap *hm = create_hashmap(7);
    int value = 42;
    assert_that(hm != NULL);
    insert_data(hm, "answer", &value, hmtest_no_collision);
    assert_ptr_equals(get_data(hm, "answer"), &value);
    value = 99;
    assert_int_equals(*(int *)get_data(hm, "answer"), 99);
    assert_ptr_equals(get_data(hm, "absent"), NULL);
    delete_hashmap(hm, NULL);
    assert_int_equals(value, 99);
}

static void test_empty_key(void) {
    HashMap *hm = create_hashmap(5);
    int value = 1;
    HMTestEntry expected[] = {{"", &value, 0}};
    insert_data(hm, "", &value, hmtest_no_collision);
    assert_ptr_equals(get_data(hm, ""), &value);
    hmtest_expect_contents(hm, expected, 1);
    remove_data(hm, "", NULL);
    assert_ptr_equals(get_data(hm, ""), NULL);
    hmtest_expect_contents(hm, NULL, 0);
    delete_hashmap(hm, NULL);
}

static void test_keys_are_copied(void) {
    HashMap *hm = create_hashmap(11);
    char key[] = "first";
    int values[] = {1, 2};
    HMTestEntry expected[] = {
        {"first", &values[0], 0}, {"other", &values[1], 0}
    };
    insert_data(hm, key, &values[0], hmtest_no_collision);
    memcpy(key, "other", sizeof(key));
    assert_ptr_equals(get_data(hm, "first"), &values[0]);
    assert_ptr_equals(get_data(hm, "other"), NULL);
    insert_data(hm, key, &values[1], hmtest_no_collision);
    memcpy(key, "xxxxx", sizeof(key));
    assert_ptr_equals(get_data(hm, "first"), &values[0]);
    assert_ptr_equals(get_data(hm, "other"), &values[1]);
    hmtest_expect_contents(hm, expected, 2);
    delete_hashmap(hm, NULL);
}

static void test_full_key_comparison(void) {
    HashMap *hm = create_hashmap(1);
    char *keys[] = {"a", "aa", "aaa", "A", "ab", "ba"};
    int values[] = {0, 1, 2, 3, 4, 5};
    for (int i = 0; i < 6; ++i) {
        insert_data(hm, keys[i], &values[i], hmtest_no_collision);
    }
    for (int i = 0; i < 6; ++i) {
        assert_ptr_equals(get_data(hm, keys[i]), &values[i]);
    }
    assert_ptr_equals(get_data(hm, "aaaa"), NULL);
    assert_ptr_equals(get_data(hm, "b"), NULL);
    delete_hashmap(hm, NULL);
}

static void test_long_keys_with_common_prefix(void) {
    HashMap *hm = create_hashmap(3);
    char first[2049];
    char second[2049];
    int values[] = {1, 2};
    memset(first, 'x', sizeof(first) - 1);
    first[sizeof(first) - 1] = '\0';
    memcpy(second, first, sizeof(first));
    second[sizeof(second) - 2] = 'y';
    insert_data(hm, first, &values[0], hmtest_no_collision);
    insert_data(hm, second, &values[1], hmtest_no_collision);
    assert_ptr_equals(get_data(hm, first), &values[0]);
    assert_ptr_equals(get_data(hm, second), &values[1]);
    remove_data(hm, first, NULL);
    assert_ptr_equals(get_data(hm, first), NULL);
    assert_ptr_equals(get_data(hm, second), &values[1]);
    delete_hashmap(hm, NULL);
}

static void test_distinct_keys_with_same_hash(void) {
    HashMap *hm = create_hashmap(17);
    char *keys[] = {"abc", "acb", "bac", "bca", "cab", "cba"};
    int values[] = {1, 2, 3, 4, 5, 6};
    for (int i = 0; i < 6; ++i) {
        insert_data(hm, keys[i], &values[i], hmtest_no_collision);
    }
    for (int i = 0; i < 6; ++i) {
        assert_ptr_equals(get_data(hm, keys[i]), &values[i]);
    }
    assert_ptr_equals(get_data(hm, "aad"), NULL); /* Also hashes to 294. */
    delete_hashmap(hm, NULL);
}

static void test_modulo_bucket_collisions(void) {
    HashMap *hm = create_hashmap(3);
    int values[] = {1, 2, 3};
    /* Different hash values, all congruent to 1 modulo 3. */
    insert_data(hm, "a", &values[0], hmtest_no_collision);
    insert_data(hm, "d", &values[1], hmtest_no_collision);
    insert_data(hm, "g", &values[2], hmtest_no_collision);
    assert_ptr_equals(get_data(hm, "a"), &values[0]);
    assert_ptr_equals(get_data(hm, "d"), &values[1]);
    assert_ptr_equals(get_data(hm, "g"), &values[2]);
    assert_ptr_equals(get_data(hm, "j"), NULL);
    delete_hashmap(hm, NULL);
}

static void test_duplicate_uses_callback_result(void) {
    HashMap *hm = create_hashmap(7);
    char first[] = "same";
    char second[] = "same";
    int old_value = 1, new_value = 2, resolved_value = 3;
    HMTestEntry expected[] = {{"same", &resolved_value, 0}};
    hmtest_expected_old = &old_value;
    hmtest_expected_new = &new_value;
    hmtest_resolved_data = &resolved_value;
    hmtest_resolve_calls = 0;
    insert_data(hm, first, &old_value, hmtest_no_collision);
    insert_data(hm, second, &new_value, hmtest_resolve);
    assert_int_equals(hmtest_resolve_calls, 1);
    assert_ptr_equals(get_data(hm, "same"), &resolved_value);
    hmtest_expect_contents(hm, expected, 1);

    /* The next collision must see the result of the previous callback. */
    hmtest_expected_old = &resolved_value;
    hmtest_expected_new = &old_value;
    hmtest_resolved_data = &new_value;
    insert_data(hm, second, &old_value, hmtest_resolve);
    assert_int_equals(hmtest_resolve_calls, 2);
    assert_ptr_equals(get_data(hm, "same"), &new_value);
    void *destroyed[] = {&new_value};
    hmtest_prepare_destroy(destroyed, 1);
    delete_hashmap(hm, hmtest_destroy);
    hmtest_check_destroy();
}

static void test_duplicate_can_keep_old_data(void) {
    HashMap *hm = create_hashmap(1);
    int old_value = 1, new_value = 2, neighbor = 3;
    HMTestEntry expected[] = {
        {"same", &old_value, 0}, {"other", &neighbor, 0}
    };
    insert_data(hm, "same", &old_value, hmtest_no_collision);
    insert_data(hm, "other", &neighbor, hmtest_no_collision);
    insert_data(hm, "same", &new_value, hmtest_keep_old);
    assert_ptr_equals(get_data(hm, "same"), &old_value);
    assert_ptr_equals(get_data(hm, "other"), &neighbor);
    hmtest_expect_contents(hm, expected, 2);
    delete_hashmap(hm, NULL);
}

static void test_replace_each_colliding_key(void) {
    HashMap *hm = create_hashmap(1);
    char *keys[] = {"one", "two", "three"};
    int old_values[] = {1, 2, 3};
    int new_values[] = {4, 5, 6};
    HMTestEntry expected[3];
    for (int i = 0; i < 3; ++i) {
        insert_data(hm, keys[i], &old_values[i], hmtest_no_collision);
    }
    for (int i = 0; i < 3; ++i) {
        insert_data(hm, keys[i], &new_values[i], hmtest_keep_new);
        for (int j = 0; j < 3; ++j) {
            assert_ptr_equals(get_data(hm, keys[j]),
                              j <= i ? &new_values[j] : &old_values[j]);
        }
        expected[i] = (HMTestEntry){keys[i], &new_values[i], 0};
    }
    hmtest_expect_contents(hm, expected, 3);
    delete_hashmap(hm, NULL);
}

static void test_iteration_visits_all_entries_once(void) {
    HashMap *hm = create_hashmap(7);
    int values[] = {1, 2, 3, 4, 5, 6};
    HMTestEntry expected[] = {
        {"", &values[0], 0}, {"ab", &values[1], 0},
        {"ba", &values[2], 0}, {"a", &values[3], 0},
        {"b", &values[4], 0}, {"c", &values[5], 0}
    };
    for (int i = 0; i < 6; ++i) {
        insert_data(hm, expected[i].key, expected[i].data, hmtest_no_collision);
    }
    hmtest_expect_contents(hm, expected, 6);
    hmtest_expect_contents(hm, expected, 6);
    for (int i = 0; i < 6; ++i) {
        assert_ptr_equals(get_data(hm, expected[i].key), expected[i].data);
    }
    delete_hashmap(hm, NULL);
}

static void test_remove_missing_key(void) {
    HashMap *hm = create_hashmap(1);
    int value = 1;
    HMTestEntry expected[] = {{"present", &value, 0}};
    hmtest_prepare_destroy(NULL, 0);
    remove_data(hm, "missing", hmtest_destroy);
    insert_data(hm, "present", &value, hmtest_no_collision);
    remove_data(hm, "missing", hmtest_destroy);
    remove_data(hm, "", NULL);
    hmtest_check_destroy();
    assert_ptr_equals(get_data(hm, "present"), &value);
    hmtest_expect_contents(hm, expected, 1);
    delete_hashmap(hm, NULL);
}

static void test_remove_calls_destructor_once(void) {
    HashMap *hm = create_hashmap(7);
    int value = 1;
    void *destroyed[] = {&value};
    insert_data(hm, "key", &value, hmtest_no_collision);
    hmtest_prepare_destroy(destroyed, 1);
    remove_data(hm, "key", hmtest_destroy);
    hmtest_check_destroy();
    assert_ptr_equals(get_data(hm, "key"), NULL);
    hmtest_expect_contents(hm, NULL, 0);
    remove_data(hm, "key", hmtest_destroy);
    delete_hashmap(hm, hmtest_destroy);
    hmtest_check_destroy();
}

/* Try all deletion orders to exercise every position in a collision chain. */
static void test_remove_colliding_keys_in_every_order(void) {
    const int orders[6][3] = {
        {0, 1, 2}, {0, 2, 1}, {1, 0, 2},
        {1, 2, 0}, {2, 0, 1}, {2, 1, 0}
    };
    char *keys[] = {"abc", "bca", "cab"};
    int values[] = {1, 2, 3};
    for (int order = 0; order < 6; ++order) {
        HashMap *hm = create_hashmap(1);
        int alive[] = {1, 1, 1};
        for (int i = 0; i < 3; ++i) {
            insert_data(hm, keys[i], &values[i], hmtest_no_collision);
        }
        for (int step = 0; step < 3; ++step) {
            int index = orders[order][step];
            HMTestEntry remaining[3];
            int count = 0;
            remove_data(hm, keys[index], NULL);
            alive[index] = 0;
            for (int i = 0; i < 3; ++i) {
                assert_ptr_equals(get_data(hm, keys[i]),
                                  alive[i] ? &values[i] : NULL);
                if (alive[i]) {
                    remaining[count++] = (HMTestEntry){keys[i], &values[i], 0};
                }
            }
            hmtest_expect_contents(hm, remaining, count);
        }
        delete_hashmap(hm, NULL);
    }
}

static void test_reinsert_removed_key(void) {
    HashMap *hm = create_hashmap(1);
    int first = 1, second = 2, neighbor = 3;
    HMTestEntry expected[] = {
        {"key", &second, 0}, {"neighbor", &neighbor, 0}
    };
    insert_data(hm, "key", &first, hmtest_no_collision);
    insert_data(hm, "neighbor", &neighbor, hmtest_no_collision);
    remove_data(hm, "key", NULL);
    insert_data(hm, "key", &second, hmtest_no_collision);
    assert_ptr_equals(get_data(hm, "key"), &second);
    assert_ptr_equals(get_data(hm, "neighbor"), &neighbor);
    hmtest_expect_contents(hm, expected, 2);
    delete_hashmap(hm, NULL);
}

static void test_delete_destroys_every_remaining_entry(void) {
    HashMap *hm = create_hashmap(7);
    int values[] = {1, 2, 3, 4, 5};
    char *keys[] = {"ab", "ba", "a", "b", ""};
    void *removed[] = {&values[1]};
    void *remaining[] = {&values[0], &values[2], &values[3], &values[4]};
    for (int i = 0; i < 5; ++i) {
        insert_data(hm, keys[i], &values[i], hmtest_no_collision);
    }
    hmtest_prepare_destroy(removed, 1);
    remove_data(hm, "ba", hmtest_destroy);
    hmtest_check_destroy();
    hmtest_prepare_destroy(remaining, 4);
    delete_hashmap(hm, hmtest_destroy);
    hmtest_check_destroy();
}

static void test_delete_calls_destructor_per_entry(void) {
    HashMap *hm = create_hashmap(1);
    int shared = 42;
    void *expected[] = {&shared, &shared, &shared};
    insert_data(hm, "first", &shared, hmtest_no_collision);
    insert_data(hm, "second", &shared, hmtest_no_collision);
    insert_data(hm, "third", &shared, hmtest_no_collision);
    hmtest_prepare_destroy(expected, 3);
    delete_hashmap(hm, hmtest_destroy);
    hmtest_check_destroy();
}

static void test_maps_are_independent(void) {
    HashMap *first = create_hashmap(1);
    HashMap *second = create_hashmap(17);
    int first_value = 1, second_value = 2, third_value = 3;
    assert_that(first != NULL && second != NULL);
    assert_that(first != second);
    insert_data(first, "same", &first_value, hmtest_no_collision);
    insert_data(second, "same", &second_value, hmtest_no_collision);
    assert_ptr_equals(get_data(first, "same"), &first_value);
    assert_ptr_equals(get_data(second, "same"), &second_value);
    remove_data(first, "same", NULL);
    assert_ptr_equals(get_data(second, "same"), &second_value);
    delete_hashmap(first, NULL);
    insert_data(second, "other", &third_value, hmtest_no_collision);
    assert_ptr_equals(get_data(second, "same"), &second_value);
    assert_ptr_equals(get_data(second, "other"), &third_value);
    delete_hashmap(second, NULL);
}

static void test_many_entries_and_reuse(void) {
    HashMap *hm = create_hashmap(3);
    int values[128];
    char keys[128][24];
    HMTestEntry expected[128];
    void *destroyed[128];
    for (int i = 0; i < 128; ++i) {
        values[i] = i;
        snprintf(keys[i], sizeof(keys[i]), "key-%d", i);
        insert_data(hm, keys[i], &values[i], hmtest_no_collision);
        expected[i] = (HMTestEntry){keys[i], &values[i], 0};
        destroyed[i] = &values[i];
    }
    hmtest_expect_contents(hm, expected, 128);
    for (int i = 0; i < 128; ++i) {
        assert_ptr_equals(get_data(hm, keys[i]), &values[i]);
    }
    for (int i = 0; i < 128; i += 2) {
        remove_data(hm, keys[i], NULL);
    }
    for (int i = 0; i < 128; ++i) {
        assert_ptr_equals(get_data(hm, keys[i]), i % 2 ? &values[i] : NULL);
    }
    for (int i = 0; i < 128; i += 2) {
        insert_data(hm, keys[i], &values[i], hmtest_no_collision);
    }
    hmtest_expect_contents(hm, expected, 128);
    hmtest_prepare_destroy(destroyed, 128);
    delete_hashmap(hm, hmtest_destroy);
    hmtest_check_destroy();
}

/* The assignment enables the optional custom-hash API with NEW_HASH. */
#ifdef NEW_HASH
static int hmtest_custom_hash_calls;

static unsigned int hmtest_constant_hash(char *key) {
    (void)key;
    ++hmtest_custom_hash_calls;
    return UINT_MAX;
}

static unsigned int hmtest_first_character_hash(char *key) {
    ++hmtest_custom_hash_calls;
    return (unsigned char)key[0];
}

static void test_custom_hash_on_empty_map(void) {
    HashMap *hm = create_hashmap(7);
    int values[] = {1, 2};
    HMTestEntry expected[] = {{"a", &values[0], 0}, {"b", &values[1], 0}};
    set_hash_function(hm, hmtest_constant_hash);
    hmtest_custom_hash_calls = 0;
    insert_data(hm, "a", &values[0], hmtest_no_collision);
    insert_data(hm, "b", &values[1], hmtest_no_collision);
    assert_that(hmtest_custom_hash_calls > 0);
    hmtest_custom_hash_calls = 0;
    assert_ptr_equals(get_data(hm, "a"), &values[0]);
    assert_ptr_equals(get_data(hm, "b"), &values[1]);
    assert_that(hmtest_custom_hash_calls > 0);
    assert_ptr_equals(get_data(hm, "c"), NULL);
    hmtest_expect_contents(hm, expected, 2);
    remove_data(hm, "a", NULL);
    assert_ptr_equals(get_data(hm, "a"), NULL);
    assert_ptr_equals(get_data(hm, "b"), &values[1]);
    delete_hashmap(hm, NULL);
}

static void test_rehash_preserves_entries(void) {
    HashMap *hm = create_hashmap(7);
    int values[] = {1, 2, 3, 4, 5};
    HMTestEntry expected[] = {
        {"ab", &values[0], 0}, {"ba", &values[1], 0},
        {"z", &values[2], 0}, {"", &values[3], 0}
    };
    for (int i = 0; i < 4; ++i) {
        insert_data(hm, expected[i].key, expected[i].data, hmtest_no_collision);
    }
    set_hash_function(hm, hmtest_constant_hash);
    for (int i = 0; i < 4; ++i) {
        assert_ptr_equals(get_data(hm, expected[i].key), expected[i].data);
    }
    hmtest_expect_contents(hm, expected, 4);
    insert_data(hm, "ba", &values[4], hmtest_keep_new);
    expected[1].data = &values[4];
    set_hash_function(hm, hmtest_first_character_hash);
    for (int i = 0; i < 4; ++i) {
        assert_ptr_equals(get_data(hm, expected[i].key), expected[i].data);
    }
    hmtest_expect_contents(hm, expected, 4);
    set_hash_function(hm, hash);
    set_hash_function(hm, hash);
    for (int i = 0; i < 4; ++i) {
        assert_ptr_equals(get_data(hm, expected[i].key), expected[i].data);
    }
    hmtest_expect_contents(hm, expected, 4);
    void *removed[] = {&values[4]};
    void *remaining[] = {&values[0], &values[2], &values[3]};
    hmtest_prepare_destroy(removed, 1);
    remove_data(hm, "ba", hmtest_destroy);
    hmtest_check_destroy();
    assert_ptr_equals(get_data(hm, "ba"), NULL);
    hmtest_prepare_destroy(remaining, 3);
    delete_hashmap(hm, hmtest_destroy);
    hmtest_check_destroy();
}
#endif

/* Register all test cases. */
void register_tests(void) {
    register_test(test_hash_ascii_sum);
    register_test(test_hash_stops_at_nul);
    register_test(test_hash_long_key);
    register_test(test_new_map_is_empty);
    register_test(test_insert_preserves_data_pointer);
    register_test(test_empty_key);
    register_test(test_keys_are_copied);
    register_test(test_full_key_comparison);
    register_test(test_long_keys_with_common_prefix);
    register_test(test_distinct_keys_with_same_hash);
    register_test(test_modulo_bucket_collisions);
    register_test(test_duplicate_uses_callback_result);
    register_test(test_duplicate_can_keep_old_data);
    register_test(test_replace_each_colliding_key);
    register_test(test_iteration_visits_all_entries_once);
    register_test(test_remove_missing_key);
    register_test(test_remove_calls_destructor_once);
    register_test(test_remove_colliding_keys_in_every_order);
    register_test(test_reinsert_removed_key);
    register_test(test_delete_destroys_every_remaining_entry);
    register_test(test_delete_calls_destructor_per_entry);
    register_test(test_maps_are_independent);
    register_test(test_many_entries_and_reuse);
#ifdef NEW_HASH
    register_test(test_custom_hash_on_empty_map);
    register_test(test_rehash_preserves_entries);
#endif
}
