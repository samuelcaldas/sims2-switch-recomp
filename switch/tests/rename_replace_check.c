/* Host check for rename_replace: a rename that replaces an existing target also on Horizon.
 * libnx's rename passes the call to the FS service, which refuses an existing target (EEXIST); the console and the
 * emulator kept registry.txt at its first save and left every later save in registry.txt.tmp. The fake file system
 * below answers like Horizon (source checked first, then the target, names compared without case as on FAT) unless
 * it is told to replace like POSIX. Pure. */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "check_support.h"
#include "rename_replace.h"

#define FAKE_FILES 8
#define FAKE_NAME_BYTES (RENAME_REPLACE_PATH_BYTES + 32)

struct fake_file { char name[FAKE_NAME_BYTES]; char content[32]; int used, directory, locked; };
struct fake_fs {
    struct fake_file files[FAKE_FILES];
    int posix_rename;      /* 1: rename replaces an existing target, as POSIX does */
    unsigned fail_mask;    /* bit n set: rename number n + 1 fails with fail_errno */
    int fail_errno;
    int renames, unlinks;
};

static struct fake_file *find(struct fake_fs *fs, const char *name)
{
    for (int i = 0; i < FAKE_FILES; ++i)
        if (fs->files[i].used && !strcasecmp(fs->files[i].name, name)) return &fs->files[i];
    return NULL;
}

static struct fake_file *put(struct fake_fs *fs, const char *name, const char *content)
{
    for (int i = 0; i < FAKE_FILES; ++i) {
        if (fs->files[i].used) continue;
        memset(&fs->files[i], 0, sizeof fs->files[i]);
        fs->files[i].used = 1;
        snprintf(fs->files[i].name, sizeof fs->files[i].name, "%s", name);
        snprintf(fs->files[i].content, sizeof fs->files[i].content, "%s", content);
        return &fs->files[i];
    }
    return NULL;
}

static const char *content_of(struct fake_fs *fs, const char *name)
{
    struct fake_file *file = find(fs, name);
    return file ? file->content : NULL;
}

static int holds(struct fake_fs *fs, const char *name, const char *content)
{
    const char *text = content_of(fs, name);
    return text && !strcmp(text, content);
}

static int file_count(struct fake_fs *fs)
{
    int count = 0;
    for (int i = 0; i < FAKE_FILES; ++i) count += fs->files[i].used;
    return count;
}

static int fake_rename(void *user, const char *from, const char *to)
{
    struct fake_fs *fs = user;
    unsigned number = (unsigned)fs->renames++;
    if (number < 32u && (fs->fail_mask >> number) & 1u) { errno = fs->fail_errno; return -1; }
    struct fake_file *source = find(fs, from);
    if (!source) { errno = ENOENT; return -1; }
    if (source->locked) { errno = EIO; return -1; }   /* libnx maps TargetLocked (FS 7) to EIO */
    struct fake_file *target = find(fs, to);
    if (target && !fs->posix_rename) { errno = EEXIST; return -1; }
    if (target && target != source) target->used = 0;
    snprintf(source->name, sizeof source->name, "%s", to);
    return 0;
}

static int fake_unlink(void *user, const char *path)
{
    struct fake_fs *fs = user;
    ++fs->unlinks;
    struct fake_file *file = find(fs, path);
    if (!file) { errno = ENOENT; return -1; }
    if (file->directory) { errno = EISDIR; return -1; }
    if (file->locked) { errno = EIO; return -1; }
    file->used = 0;
    return 0;
}

static int fake_kind(void *user, const char *path)
{
    struct fake_file *file = find(user, path);
    if (!file) return RENAME_REPLACE_NONE;
    return file->directory ? RENAME_REPLACE_OTHER : RENAME_REPLACE_FILE;
}

static struct rename_replace_ops ops_for(struct fake_fs *fs)
{
    struct rename_replace_ops ops = { fake_rename, fake_unlink, fake_kind, fs };
    return ops;
}

static void a_missing_target_is_a_plain_rename(void)
{
    struct fake_fs fs = {0};
    struct rename_replace_ops ops = ops_for(&fs);
    put(&fs, "registry.txt.tmp", "new");
    CHECK_EQ(rename_replace_with(&ops, "registry.txt.tmp", "registry.txt"), RENAME_REPLACE_MOVED);
    CHECK(holds(&fs, "registry.txt", "new"));
    CHECK_EQ(file_count(&fs), 1);
    CHECK_EQ(fs.unlinks, 0);
}

static void an_existing_target_is_set_aside_replaced_and_its_old_copy_removed(void)
{
    struct fake_fs fs = {0};
    struct rename_replace_ops ops = ops_for(&fs);
    put(&fs, "registry.txt", "old");
    put(&fs, "registry.txt.tmp", "new");
    CHECK_EQ(rename_replace_with(&ops, "registry.txt.tmp", "registry.txt"), RENAME_REPLACE_REPLACED);
    CHECK(holds(&fs, "registry.txt", "new"));
    CHECK(!find(&fs, "registry.txt.tmp"));
    CHECK(!find(&fs, "registry.txt" RENAME_REPLACE_ASIDE));
    CHECK_EQ(file_count(&fs), 1);
}

static void a_rename_that_already_replaces_never_deletes(void)
{
    struct fake_fs fs = {0};
    struct rename_replace_ops ops = ops_for(&fs);
    fs.posix_rename = 1;
    put(&fs, "a", "old");
    put(&fs, "a.tmp", "new");
    CHECK_EQ(rename_replace_with(&ops, "a.tmp", "a"), RENAME_REPLACE_MOVED);
    CHECK(holds(&fs, "a", "new"));
    CHECK_EQ(fs.unlinks, 0);
    CHECK_EQ(fs.renames, 1);
}

static void a_missing_source_never_touches_the_target(void)
{
    struct fake_fs fs = {0};
    struct rename_replace_ops ops = ops_for(&fs);
    put(&fs, "registry.txt", "old");
    errno = 0;
    CHECK_EQ(rename_replace_with(&ops, "registry.txt.tmp", "registry.txt"), RENAME_REPLACE_FAILED);
    CHECK_EQ(errno, ENOENT);
    CHECK(holds(&fs, "registry.txt", "old"));
    CHECK_EQ(fs.unlinks, 0);
    CHECK_EQ(fs.renames, 1);
}

static void a_source_gone_after_the_first_rename_never_touches_the_target(void)
{
    struct fake_fs fs = {0};
    struct rename_replace_ops ops = ops_for(&fs);
    put(&fs, "b", "old");
    fs.fail_mask = 1u;
    fs.fail_errno = EEXIST;
    errno = 0;
    CHECK_EQ(rename_replace_with(&ops, "a", "b"), RENAME_REPLACE_FAILED);
    CHECK_EQ(errno, ENOENT);
    CHECK(holds(&fs, "b", "old"));
    CHECK_EQ(fs.unlinks, 0);
    CHECK_EQ(fs.renames, 1);
}

static void a_target_gone_after_the_first_rename_gets_one_more_plain_rename(void)
{
    struct fake_fs fs = {0};
    struct rename_replace_ops ops = ops_for(&fs);
    put(&fs, "a", "new");
    fs.fail_mask = 1u;
    fs.fail_errno = EEXIST;
    CHECK_EQ(rename_replace_with(&ops, "a", "b"), RENAME_REPLACE_MOVED);
    CHECK(holds(&fs, "b", "new"));
    CHECK_EQ(fs.unlinks, 0);
}

static void a_name_that_differs_only_in_case_is_never_touched(void)
{
    struct fake_fs fs = {0};
    struct rename_replace_ops ops = ops_for(&fs);
    put(&fs, "Neighborhoods/N001.package", "only copy");
    errno = 0;
    CHECK_EQ(rename_replace_with(&ops, "Neighborhoods/N001.package", "Neighborhoods/n001.package"), RENAME_REPLACE_FAILED);
    CHECK_EQ(errno, EEXIST);
    CHECK(holds(&fs, "Neighborhoods/N001.package", "only copy"));
    CHECK_EQ(file_count(&fs), 1);
    CHECK_EQ(fs.unlinks, 0);
    CHECK_EQ(fs.renames, 1);
}

static void a_target_that_cannot_be_set_aside_keeps_both_files(void)
{
    struct fake_fs fs = {0};
    struct rename_replace_ops ops = ops_for(&fs);
    put(&fs, "b", "old")->locked = 1;
    put(&fs, "a", "new");
    errno = 0;
    CHECK_EQ(rename_replace_with(&ops, "a", "b"), RENAME_REPLACE_FAILED);
    CHECK_EQ(errno, EIO);
    CHECK(holds(&fs, "a", "new"));
    CHECK(holds(&fs, "b", "old"));
    CHECK_EQ(file_count(&fs), 2);
}

static void a_folder_target_is_never_replaced(void)
{
    struct fake_fs fs = {0};
    struct rename_replace_ops ops = ops_for(&fs);
    put(&fs, "folder", "")->directory = 1;
    put(&fs, "a", "new");
    errno = 0;
    CHECK_EQ(rename_replace_with(&ops, "a", "folder"), RENAME_REPLACE_FAILED);
    CHECK_EQ(errno, EISDIR);
    CHECK(find(&fs, "folder") && find(&fs, "folder")->directory);
    CHECK(holds(&fs, "a", "new"));
    CHECK_EQ(fs.unlinks, 0);
    CHECK_EQ(fs.renames, 1);
}

static void a_folder_source_never_replaces_a_file(void)
{
    struct fake_fs fs = {0};
    struct rename_replace_ops ops = ops_for(&fs);
    put(&fs, "b", "old");
    put(&fs, "folder", "")->directory = 1;
    errno = 0;
    CHECK_EQ(rename_replace_with(&ops, "folder", "b"), RENAME_REPLACE_FAILED);
    CHECK_EQ(errno, ENOTDIR);
    CHECK(holds(&fs, "b", "old"));
    CHECK_EQ(fs.unlinks, 0);
    CHECK_EQ(fs.renames, 1);
}

static void a_failed_final_rename_puts_the_old_target_back(void)
{
    struct fake_fs fs = {0};
    struct rename_replace_ops ops = ops_for(&fs);
    put(&fs, "b", "old");
    put(&fs, "a", "new");
    fs.fail_mask = 1u << 2;      /* 1: EEXIST, 2: b set aside, 3: a -> b fails */
    fs.fail_errno = EIO;
    errno = 0;
    CHECK_EQ(rename_replace_with(&ops, "a", "b"), RENAME_REPLACE_FAILED);
    CHECK_EQ(errno, EIO);
    CHECK(holds(&fs, "b", "old"));
    CHECK(holds(&fs, "a", "new"));
    CHECK(!find(&fs, "b" RENAME_REPLACE_ASIDE));
    CHECK_EQ(file_count(&fs), 2);
}

static void a_failed_restore_keeps_both_copies_and_recovery_prefers_the_new_one(void)
{
    struct fake_fs fs = {0};
    struct rename_replace_ops ops = ops_for(&fs);
    put(&fs, "registry.txt", "old");
    put(&fs, "registry.txt.tmp", "new");
    fs.fail_mask = (1u << 2) | (1u << 3);   /* the final rename and the restore both fail */
    fs.fail_errno = EIO;
    errno = 0;
    CHECK_EQ(rename_replace_with(&ops, "registry.txt.tmp", "registry.txt"), RENAME_REPLACE_FAILED);
    CHECK_EQ(errno, EIO);
    CHECK(!find(&fs, "registry.txt"));
    CHECK(holds(&fs, "registry.txt" RENAME_REPLACE_ASIDE, "old"));
    CHECK(holds(&fs, "registry.txt.tmp", "new"));
    fs.fail_mask = 0;
    CHECK_EQ(rename_replace_recover_with(&ops, "registry.txt", "registry.txt.tmp"), 1);
    CHECK(holds(&fs, "registry.txt", "new"));
    CHECK(!find(&fs, "registry.txt.tmp"));
}

static void recovery_without_a_temp_restores_the_copy_set_aside(void)
{
    struct fake_fs fs = {0};
    struct rename_replace_ops ops = ops_for(&fs);
    put(&fs, "registry.txt" RENAME_REPLACE_ASIDE, "old");
    CHECK_EQ(rename_replace_recover_with(&ops, "registry.txt", "registry.txt.tmp"), 1);
    CHECK(holds(&fs, "registry.txt", "old"));
    CHECK_EQ(file_count(&fs), 1);
}

static void a_stale_copy_set_aside_earlier_is_removed_first(void)
{
    struct fake_fs fs = {0};
    struct rename_replace_ops ops = ops_for(&fs);
    put(&fs, "b", "old");
    put(&fs, "b" RENAME_REPLACE_ASIDE, "older");
    put(&fs, "a", "new");
    CHECK_EQ(rename_replace_with(&ops, "a", "b"), RENAME_REPLACE_REPLACED);
    CHECK(holds(&fs, "b", "new"));
    CHECK_EQ(file_count(&fs), 1);
}

static void a_target_name_with_no_room_for_the_aside_name_is_left_alone(void)
{
    struct fake_fs fs = {0};
    struct rename_replace_ops ops = ops_for(&fs);
    char longest[RENAME_REPLACE_PATH_BYTES];
    memset(longest, 'x', sizeof longest - 8);
    longest[sizeof longest - 8] = 0;
    put(&fs, longest, "old");
    put(&fs, "a", "new");
    errno = 0;
    CHECK_EQ(rename_replace_with(&ops, "a", longest), RENAME_REPLACE_FAILED);
    CHECK_EQ(errno, ENAMETOOLONG);
    CHECK(holds(&fs, longest, "old"));
    CHECK(holds(&fs, "a", "new"));
    CHECK_EQ(fs.unlinks, 0);
}

static void an_error_other_than_exists_is_returned_untouched(void)
{
    struct fake_fs fs = {0};
    struct rename_replace_ops ops = ops_for(&fs);
    put(&fs, "b", "old");
    put(&fs, "a", "new");
    fs.fail_mask = 1u;
    fs.fail_errno = EACCES;
    errno = 0;
    CHECK_EQ(rename_replace_with(&ops, "a", "b"), RENAME_REPLACE_FAILED);
    CHECK_EQ(errno, EACCES);
    CHECK_EQ(fs.unlinks, 0);
    CHECK_EQ(fs.renames, 1);
    CHECK(holds(&fs, "b", "old"));
}

static void recovery_never_lets_a_stale_temp_win(void)
{
    struct fake_fs fs = {0};
    struct rename_replace_ops ops = ops_for(&fs);
    put(&fs, "registry.txt", "current");
    put(&fs, "registry.txt.tmp", "stale");
    CHECK_EQ(rename_replace_recover_with(&ops, "registry.txt", "registry.txt.tmp"), 0);
    CHECK(holds(&fs, "registry.txt", "current"));
    CHECK(holds(&fs, "registry.txt.tmp", "stale"));
    struct fake_fs empty = {0};
    struct rename_replace_ops none = ops_for(&empty);
    CHECK_EQ(rename_replace_recover_with(&none, "registry.txt", "registry.txt.tmp"), 0);
    CHECK_EQ(empty.renames, 0);
}

static void bad_arguments_touch_nothing(void)
{
    struct fake_fs fs = {0};
    struct rename_replace_ops ops = ops_for(&fs);
    struct rename_replace_ops partial = { fake_rename, NULL, fake_kind, &fs };
    put(&fs, "b", "old");
    errno = 0;
    CHECK_EQ(rename_replace_with(NULL, "a", "b"), RENAME_REPLACE_FAILED);
    CHECK_EQ(errno, EINVAL);
    CHECK_EQ(rename_replace_with(&partial, "a", "b"), RENAME_REPLACE_FAILED);
    CHECK_EQ(rename_replace_with(&ops, NULL, "b"), RENAME_REPLACE_FAILED);
    CHECK_EQ(rename_replace_with(&ops, "a", NULL), RENAME_REPLACE_FAILED);
    CHECK_EQ(rename_replace_recover_with(&ops, NULL, "b.tmp"), 0);
    CHECK_EQ(rename_replace_recover_with(&ops, "b", NULL), 0);
    CHECK_EQ(fs.renames + fs.unlinks, 0);
}

static int write_text(const char *path, const char *text)
{
    FILE *f = fopen(path, "w");
    if (!f) return 0;
    int ok = fputs(text, f) >= 0;
    return fclose(f) == 0 && ok;
}

static int file_holds(const char *path, const char *text)
{
    char got[16] = {0};
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    int ok = fgets(got, sizeof got, f) != NULL;
    fclose(f);
    return ok && !strcmp(got, text);
}

static void the_libc_calls_answer_on_this_host(void)
{
    char folder[] = "/tmp/rename_replace_check_XXXXXX";
    CHECK(mkdtemp(folder) != NULL);
    char from[128], to[128];
    snprintf(from, sizeof from, "%s/a.tmp", folder);
    snprintf(to, sizeof to, "%s/a", folder);
    CHECK(write_text(to, "old"));
    CHECK(write_text(from, "new"));
    CHECK_EQ(rename_replace_libc()->kind(NULL, to), RENAME_REPLACE_FILE);
    CHECK_EQ(rename_replace_libc()->kind(NULL, folder), RENAME_REPLACE_OTHER);
    CHECK_EQ(rename_replace(from, to), 0);
    CHECK(file_holds(to, "new"));
    CHECK_EQ(rename_replace_libc()->kind(NULL, from), RENAME_REPLACE_NONE);
    CHECK(write_text(from, "newer"));
    CHECK_EQ(unlink(to), 0);
    CHECK_EQ(rename_replace_recover(to, from), 1);
    CHECK(file_holds(to, "newer"));
    unlink(to);
    rmdir(folder);
}

int main(void)
{
    a_missing_target_is_a_plain_rename();
    an_existing_target_is_set_aside_replaced_and_its_old_copy_removed();
    a_rename_that_already_replaces_never_deletes();
    a_missing_source_never_touches_the_target();
    a_source_gone_after_the_first_rename_never_touches_the_target();
    a_target_gone_after_the_first_rename_gets_one_more_plain_rename();
    a_name_that_differs_only_in_case_is_never_touched();
    a_target_that_cannot_be_set_aside_keeps_both_files();
    a_folder_target_is_never_replaced();
    a_folder_source_never_replaces_a_file();
    a_failed_final_rename_puts_the_old_target_back();
    a_failed_restore_keeps_both_copies_and_recovery_prefers_the_new_one();
    recovery_without_a_temp_restores_the_copy_set_aside();
    a_stale_copy_set_aside_earlier_is_removed_first();
    a_target_name_with_no_room_for_the_aside_name_is_left_alone();
    an_error_other_than_exists_is_returned_untouched();
    recovery_never_lets_a_stale_temp_win();
    bad_arguments_touch_nothing();
    the_libc_calls_answer_on_this_host();
    return check_finish("rename_replace");
}
