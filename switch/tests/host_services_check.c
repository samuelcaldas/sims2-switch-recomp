/* Host check for switch/host services: SHA-256 vectors, UUID format, clock, random, POSIX files. */
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "check_support.h"
#include "file_system_posix.h"
#include "platform_services.h"
#include "recovery_environment.h"
#include "sha256.h"
#include "uuid_source.h"

static void hash_text(const char *text, size_t repeat, char hex[SHA256_HEX_BYTES])
{
    struct sha256_state state;
    uint8_t digest[SHA256_DIGEST_BYTES];
    sha256_init(&state);
    for (size_t index = 0; index < repeat; ++index)
        sha256_update(&state, text, strlen(text));
    sha256_final(&state, digest);
    sha256_to_hex(digest, hex);
}

static void check_sha256_vectors(void)
{
    char hex[SHA256_HEX_BYTES];
    hash_text("", 0, hex);
    CHECK(strcmp(hex, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855") == 0);
    hash_text("abc", 1, hex);
    CHECK(strcmp(hex, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") == 0);
    hash_text("a", 1000000, hex); /* FIPS 180-4 long message: one million 'a' */
    CHECK(strcmp(hex, "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0") == 0);
}

static void check_sha256_chunking_is_irrelevant(void)
{
    const char *text = "The quick brown fox jumps over the lazy dog";
    struct sha256_state state;
    uint8_t digest[SHA256_DIGEST_BYTES];
    char hex[SHA256_HEX_BYTES];
    sha256_init(&state);
    for (size_t index = 0; index < strlen(text); ++index)
        sha256_update(&state, text + index, 1);
    sha256_final(&state, digest);
    sha256_to_hex(digest, hex);
    CHECK(strcmp(hex, "d7a8fbb307d7809469ca9abcb0082e4f8d5651e46d3cdb762d02d0bf37c9e592") == 0);
}

static void check_uuid_format(void)
{
    uint8_t bytes[UUID_RANDOM_BYTES];
    char text[UUID_TEXT_BYTES];
    memset(bytes, 0xFF, sizeof bytes);
    uuid_format_v4(bytes, text);
    CHECK(strcmp(text, "ffffffff-ffff-4fff-bfff-ffffffffffff") == 0);
    memset(bytes, 0, sizeof bytes);
    uuid_format_v4(bytes, text);
    CHECK(strcmp(text, "00000000-0000-4000-8000-000000000000") == 0);
    CHECK_EQ(strlen(text), 36);
}

static void check_clock_is_monotonic(void)
{
    struct monotonic_clock clock = monotonic_clock_platform();
    uint64_t first = clock.now_ms(clock.user);
    uint64_t second = clock.now_ms(clock.user);
    CHECK(second >= first);
}

static void check_random_fills_and_varies(void)
{
    struct random_source random = random_source_platform();
    uint8_t first[16] = {0}, second[16] = {0};
    CHECK(random.fill(random.user, first, sizeof first));
    CHECK(random.fill(random.user, second, sizeof second));
    CHECK(memcmp(first, second, sizeof first) != 0);
}

struct tree { char root[256]; };

static void make_tree(struct tree *tree)
{
    snprintf(tree->root, sizeof tree->root, "/tmp/sims2-host-check-XXXXXX");
    CHECK(mkdtemp(tree->root) != NULL);
}

static void remove_tree(const struct tree *tree)
{
    char command[300];
    snprintf(command, sizeof command, "rm -rf '%s'", tree->root);
    CHECK_EQ(system(command), 0);
}

static void check_files_round_trip(const struct file_system *files)
{
    char out[64];
    size_t length = 0;
    CHECK_EQ(files->make_directories(files->user, "a/b/c"), FILE_OK);
    CHECK_EQ(files->make_directories(files->user, "a/b/c"), FILE_OK);
    CHECK_EQ(files->write_atomic(files->user, "a/b/c/f.txt", "hello", 5), FILE_OK);
    CHECK_EQ(files->read_file(files->user, "a/b/c/f.txt", out, sizeof out, &length), FILE_OK);
    CHECK_EQ(length, 5);
    CHECK(strcmp(out, "hello") == 0);
    CHECK_EQ(files->write_atomic(files->user, "a/b/c/f.txt", "bye", 3), FILE_OK);
    CHECK_EQ(files->read_file(files->user, "a/b/c/f.txt", out, sizeof out, &length), FILE_OK);
    CHECK(strcmp(out, "bye") == 0);
    CHECK_EQ(files->read_file(files->user, "a/b/c/f.txt", out, 3, &length), FILE_TOO_LARGE);
    CHECK_EQ(files->read_file(files->user, "a/missing", out, sizeof out, &length), FILE_NOT_FOUND);
    CHECK_EQ(files->kind_of(files->user, "a/b"), FILE_KIND_DIRECTORY);
    CHECK_EQ(files->kind_of(files->user, "a/b/c/f.txt"), FILE_KIND_FILE);
    CHECK_EQ(files->kind_of(files->user, "nope"), FILE_KIND_NONE);
}

static int count_entries;
static void count_visit(void *user, const char *name, enum file_kind kind)
{
    (void)user; (void)kind;
    CHECK(strcmp(name, ".") != 0 && strcmp(name, "..") != 0);
    ++count_entries;
}

static void check_move_list_remove(const struct file_system *files)
{
    CHECK_EQ(files->write_atomic(files->user, "a/b/c/g.txt", "x", 1), FILE_OK);
    CHECK_EQ(files->move_file(files->user, "a/b/c/g.txt", "a/b/c/f.txt"), FILE_EXISTS);
    CHECK_EQ(files->move_file(files->user, "a/b/c/g.txt", "a/b/c/h.txt"), FILE_OK);
    count_entries = 0;
    CHECK_EQ(files->list_directory(files->user, "a/b/c", count_visit, NULL), FILE_OK);
    CHECK_EQ(count_entries, 2);
    CHECK_EQ(files->remove_file(files->user, "a/b/c/h.txt"), FILE_OK);
    CHECK_EQ(files->remove_file(files->user, "a/b/c/h.txt"), FILE_NOT_FOUND);
    CHECK_EQ(files->move_file(files->user, "a/b", "moved"), FILE_OK);
    CHECK_EQ(files->kind_of(files->user, "moved/c/f.txt"), FILE_KIND_FILE);
}

static void check_bad_paths(const struct file_system *files)
{
    char out[8];
    size_t length;
    CHECK_EQ(files->read_file(files->user, "../etc/passwd", out, sizeof out, &length), FILE_BAD_ARGUMENT);
    CHECK_EQ(files->write_atomic(files->user, "a/../../x", "1", 1), FILE_BAD_ARGUMENT);
    CHECK_EQ(files->read_file(files->user, NULL, out, sizeof out, &length), FILE_BAD_ARGUMENT);
    CHECK_EQ(files->kind_of(files->user, "../x"), FILE_KIND_NONE);
}

static void check_posix_files(void)
{
    struct tree tree;
    struct file_system_posix state;
    struct file_system files;
    make_tree(&tree);
    CHECK(file_system_posix_init(&state, tree.root));
    files = file_system_posix_table(&state);
    CHECK(file_system_is_complete(&files));
    check_files_round_trip(&files);
    check_move_list_remove(&files);
    check_bad_paths(&files);
    CHECK(!file_system_posix_init(&state, ""));
    CHECK(!file_system_posix_init(&state, NULL));
    remove_tree(&tree);
}

static void check_failed_atomic_write_keeps_old_file(void)
{
    struct tree tree;
    struct file_system_posix state;
    struct file_system files;
    char out[16], target[300];
    size_t length;
    make_tree(&tree);
    file_system_posix_init(&state, tree.root);
    files = file_system_posix_table(&state);
    CHECK_EQ(files.write_atomic(files.user, "keep.txt", "old", 3), FILE_OK);
    snprintf(target, sizeof target, "%s/keep.txt.tmp", tree.root);
    CHECK_EQ(mkdir(target, 0700), 0); /* a directory squats on the temp name: the write must fail */
    CHECK(files.write_atomic(files.user, "keep.txt", "new", 3) != FILE_OK);
    CHECK_EQ(files.read_file(files.user, "keep.txt", out, sizeof out, &length), FILE_OK);
    CHECK(strcmp(out, "old") == 0);
    remove_tree(&tree);
}

static void check_make_directories_creates_missing_root(void) /* found in the emulator */
{
    struct tree tree;
    struct file_system_posix state;
    struct file_system files;
    char nested[300], out[8];
    size_t length;
    make_tree(&tree);
    snprintf(nested, sizeof nested, "%s/not-yet", tree.root);
    file_system_posix_init(&state, nested);
    files = file_system_posix_table(&state);
    CHECK_EQ(files.make_directories(files.user, "work/inner"), FILE_OK);
    CHECK_EQ(files.write_atomic(files.user, "work/inner/a", "x", 1), FILE_OK);
    CHECK_EQ(files.read_file(files.user, "work/inner/a", out, sizeof out, &length), FILE_OK);
    remove_tree(&tree);
}

static void check_recovery_environment(void)
{
    struct tree tree;
    struct file_system_posix state;
    struct file_system files;
    struct recovery_host host = {0};
    struct recovery_environment environment;
    char hex[RECOVERY_HASH_BYTES], first[RECOVERY_UUID_BYTES], second[RECOVERY_UUID_BYTES];
    make_tree(&tree);
    file_system_posix_init(&state, tree.root);
    files = file_system_posix_table(&state);
    host.files_state = &state;
    host.clock = monotonic_clock_platform();
    host.random = random_source_platform();
    environment = recovery_environment_make(&files, &host);
    CHECK_EQ(files.write_atomic(files.user, "p.package", "abc", 3), FILE_OK);
    CHECK(environment.hash_file(environment.user, "p.package", hex));
    CHECK(strcmp(hex, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") == 0);
    CHECK(!environment.hash_file(environment.user, "absent.package", hex));
    environment.make_uuid(environment.user, first);
    environment.make_uuid(environment.user, second);
    CHECK(strcmp(first, second) != 0);
    CHECK_EQ(first[14], '4');
    uint64_t before = environment.now_millis(environment.user);
    CHECK(environment.now_millis(environment.user) >= before);
    remove_tree(&tree);
}

static bool failing_fill(void *user, void *out, size_t length)
{
    (void)user; (void)out; (void)length;
    return false;
}

static void check_uuid_unique_when_random_fails(void)
{
    struct file_system_posix state;
    struct file_system files;
    struct recovery_host host = {0};
    struct recovery_environment environment;
    char first[RECOVERY_UUID_BYTES], second[RECOVERY_UUID_BYTES];
    file_system_posix_init(&state, "/tmp");
    files = file_system_posix_table(&state);
    host.files_state = &state;
    host.clock = monotonic_clock_platform();
    host.random.fill = failing_fill;
    environment = recovery_environment_make(&files, &host);
    environment.make_uuid(environment.user, first);
    environment.make_uuid(environment.user, second);
    CHECK(strcmp(first, second) != 0);
    CHECK_EQ(strlen(first), 36);
}

int main(void)
{
    check_sha256_vectors();
    check_sha256_chunking_is_irrelevant();
    check_uuid_format();
    check_clock_is_monotonic();
    check_random_fills_and_varies();
    check_posix_files();
    check_failed_atomic_write_keeps_old_file();
    check_make_directories_creates_missing_root();
    check_recovery_environment();
    check_uuid_unique_when_random_fails();
    return check_finish("host_services");
}
