/* Host check for neighborhood_recovery over the fake file system with injected hash, uuid and clock. */
#include <stdio.h>
#include <string.h>

#include "check_support.h"
#include "fake_file_system.h"
#include "neighborhood_recovery.h"

#define BASE "sdmc:/Sims2"
#define STATE "sdmc:/state"
#define ROOT BASE "/userdata/Documents/EA Games/The Sims 2 Legacy/Neighborhoods"
#define RECORD STATE "/neighborhood-recovery.properties"

struct world {
    struct fake_fs fake;
    struct file_system files;
    struct recovery_environment env;
    unsigned uuids;
    uint64_t now;
    bool fail_hash;
    int hashes;
};

static bool fake_hash(void *user, const char *path, char hex[RECOVERY_HASH_BYTES])
{
    struct world *world = user;
    struct fake_entry *entry = fake_find(&world->fake, path);
    uint64_t state = 1469598103934665603ull;
    ++world->hashes;
    if (world->fail_hash || entry == NULL)
        return false;
    for (size_t index = 0; index < entry->length; ++index)
        state = (state ^ (unsigned char)entry->data[index]) * 1099511628211ull;
    snprintf(hex, RECOVERY_HASH_BYTES, "%016llx%016llx%016llx%016llx", (unsigned long long)state,
             (unsigned long long)~state, (unsigned long long)(state >> 7), (unsigned long long)(state << 3));
    return true;
}

static void fake_uuid(void *user, char out[RECOVERY_UUID_BYTES])
{
    struct world *world = user;
    snprintf(out, RECOVERY_UUID_BYTES, "%08x-0000-4000-8000-000000000000", ++world->uuids);
}

static uint64_t fake_now(void *user)
{
    return ((struct world *)user)->now;
}

static void world_init(struct world *world)
{
    memset(world, 0, sizeof *world);
    world->files = fake_interface(&world->fake);
    world->env = (struct recovery_environment){&world->files, world, fake_hash, fake_uuid, fake_now};
    world->now = 1700000000123ull;
    fake_put_text(&world->fake, STATE "/keep.txt", "state dir exists");
}

static void put_package(struct world *world, const char *folder, const char *name, const char *content)
{
    char path[RECOVERY_PATH_BYTES];
    snprintf(path, sizeof path, ROOT "/%s/%s", folder, name);
    fake_put_text(&world->fake, path, content);
}

static void check_profile_names(void) /* rows R1..R4 */
{
    struct world world;
    char suffix64[80] = "userdata-qa-";
    char suffix65[80] = "userdata-qa-";
    world_init(&world);
    put_package(&world, "N001", "N001_Neighborhood.package", "data");
    CHECK_EQ(recovery_record(&world.env, STATE, BASE, "userdata", "N001"), RECOVERY_OK);
    CHECK_EQ(recovery_record(&world.env, STATE, BASE, "userdata-qa-abc_DEF-1", "N001"), RECOVERY_NOT_IDENTIFIED); /* valid name, other tree */
    memset(suffix64 + 12, 'a', 64);
    memset(suffix65 + 12, 'a', 65);
    suffix64[76] = suffix65[77] = '\0';
    CHECK_EQ(recovery_record(&world.env, STATE, BASE, suffix64, "N001"), RECOVERY_NOT_IDENTIFIED);
    CHECK_EQ(recovery_record(&world.env, STATE, BASE, suffix65, "N001"), RECOVERY_INVALID_PROFILE);
    static const char *const bad[] = {"", "userdata-qa-", "userdata2", "xuserdata", "userdata-qa-a/b", "../userdata",
                                      "userdata-QA-x", "userdata-qa-a.b", "userdata/", "USERDATA", " userdata"};
    for (size_t index = 0; index < sizeof bad / sizeof bad[0]; ++index)
        CHECK_EQ(recovery_record(&world.env, STATE, BASE, bad[index], "N001"), RECOVERY_INVALID_PROFILE);
    CHECK_EQ(recovery_record(&world.env, STATE, BASE, NULL, "N001"), RECOVERY_BAD_ARGUMENT);
    fake_free(&world.fake);
}

static void check_scoring_and_ambiguity(void) /* rows R5..R12 */
{
    struct world world;
    struct recovery_entry entry;
    world_init(&world);
    put_package(&world, "N001", "N001_Neighborhood.package", "one");
    put_package(&world, "N002", "N002_Suburb1.package", "two");
    put_package(&world, "N002", "N002_Neighborhood.package", "three");
    CHECK_EQ(recovery_record(&world.env, STATE, BASE, "userdata", "N001"), RECOVERY_OK);
    CHECK_EQ(recovery_load(&world.env, STATE, BASE, &entry), RECOVERY_OK);
    CHECK_EQ(strcmp(entry.package, "N001_Neighborhood.package"), 0);
    CHECK_EQ(recovery_record(&world.env, STATE, BASE, "userdata", "N001\nN002_Suburb1"), RECOVERY_OK); /* 1 vs 2: 2 wins */
    recovery_load(&world.env, STATE, BASE, &entry);
    CHECK_EQ(strcmp(entry.package, "N002_Suburb1.package"), 0);
    CHECK_EQ(recovery_record(&world.env, STATE, BASE, "userdata", "N002_Suburb1\nN001\nC:\\x\\N001\\N001_Neighborhood.package"), RECOVERY_OK); /* score 3 wins */
    recovery_load(&world.env, STATE, BASE, &entry);
    CHECK_EQ(strcmp(entry.package, "N001_Neighborhood.package"), 0);
    CHECK_EQ(recovery_record(&world.env, STATE, BASE, "userdata", "N001\nN002"), RECOVERY_AMBIGUOUS_IDENTITY);
    CHECK_EQ(recovery_record(&world.env, STATE, BASE, "userdata", "N002/N002_Suburb1.package\nN002/N002_Neighborhood.package"), RECOVERY_AMBIGUOUS_IDENTITY);
    CHECK_EQ(recovery_record(&world.env, STATE, BASE, "userdata", "N001\nn001\nN001/"), RECOVERY_OK); /* same file, other spellings */
    CHECK_EQ(recovery_record(&world.env, STATE, BASE, "userdata", " \t N001 \r\n\n  \n"), RECOVERY_OK);
    fake_free(&world.fake);
}

static void check_unidentified_and_limits(void) /* rows R13..R19 */
{
    struct world world;
    char info[1100];
    world_init(&world);
    put_package(&world, "N001", "N001_Neighborhood.package", "one");
    CHECK_EQ(recovery_record(&world.env, STATE, BASE, "userdata", "nothing here\n/\n\n12345"), RECOVERY_NOT_IDENTIFIED);
    CHECK_EQ(recovery_record(&world.env, STATE, BASE, "userdata", ""), RECOVERY_NOT_IDENTIFIED);
    CHECK_EQ(recovery_record(&world.env, STATE, BASE, "userdata", NULL), RECOVERY_MISSING_IDENTITY);
    memset(info, '\n', 1024);
    info[1024] = '\0';
    memcpy(info, "N001", 4);
    CHECK_EQ(recovery_record(&world.env, STATE, BASE, "userdata", info), RECOVERY_OK);   /* exactly 1024 */
    memcpy(info + 1024, "\n", 2);
    CHECK_EQ(recovery_record(&world.env, STATE, BASE, "userdata", info), RECOVERY_MISSING_IDENTITY); /* 1025 */
    put_package(&world, "N01", "N01_Neighborhood.package", "x");
    put_package(&world, "N1234567", "N1234567_Neighborhood.package", "x");
    CHECK_EQ(recovery_record(&world.env, STATE, BASE, "userdata", "N0001"), RECOVERY_NOT_IDENTIFIED);  /* folder absent */
    CHECK_EQ(recovery_record(&world.env, STATE, BASE, "userdata", "N01"), RECOVERY_NOT_IDENTIFIED);    /* id too short */
    CHECK_EQ(recovery_record(&world.env, STATE, BASE, "userdata", "N1234567"), RECOVERY_NOT_IDENTIFIED); /* id too long */
    fake_free(&world.fake);
}

static void check_package_name_forms(void) /* rows R20..R22 */
{
    struct world world;
    struct recovery_entry entry;
    static const char *const good[] = {"N001_Neighborhood.package", "N001_Suburb12.package", "N001_University3.package",
                                       "N001_Downtown99.package", "N001_Vacation1.package", "N001_NEIGHBORHOOD.PACKAGE"};
    static const char *const bad[] = {"N001_Suburb.package", "N001_Neighborhood2.package", "N001_Other.package",
                                      "N001_Suburb1.pkg", "N001Neighborhood.package", "N0_Neighborhood.package"};
    world_init(&world);
    for (size_t index = 0; index < sizeof good / sizeof good[0]; ++index) {
        if (index > 0)
            fake_remove(&world.fake, ROOT "/N001/N001_Neighborhood.package");
        char previous[RECOVERY_PATH_BYTES];
        if (index > 0) {
            snprintf(previous, sizeof previous, ROOT "/N001/%s", good[index - 1]);
            fake_remove(&world.fake, previous);
        }
        put_package(&world, "N001", good[index], "x");
        CHECK_EQ(recovery_record(&world.env, STATE, BASE, "userdata", good[index]), RECOVERY_OK);
        CHECK_EQ(recovery_load(&world.env, STATE, BASE, &entry), RECOVERY_OK);
    }
    for (size_t index = 0; index < sizeof bad / sizeof bad[0]; ++index)
        CHECK_EQ(recovery_record(&world.env, STATE, BASE, "userdata", bad[index]), RECOVERY_NOT_IDENTIFIED);
    fake_free(&world.fake);
}

static void check_missing_package_and_directory_cases(void) /* rows R23..R26 */
{
    struct world world;
    struct recovery_entry entry;
    world_init(&world);
    fake_put_text(&world.fake, ROOT "/N001/other.txt", "town folder only");
    CHECK_EQ(recovery_record(&world.env, STATE, BASE, "userdata", "N001"), RECOVERY_OK);
    CHECK(strstr(fake_find(&world.fake, RECORD)->data, "sha256=missing\n") != NULL);
    CHECK_EQ(recovery_load(&world.env, STATE, BASE, &entry), RECOVERY_OK);
    CHECK_EQ(strcmp(entry.hash, "missing"), 0);
    fake_put_text(&world.fake, ROOT "/N002/N002_Neighborhood.package/inner.txt", "a directory named like a package");
    CHECK_EQ(recovery_record(&world.env, STATE, BASE, "userdata", "N002"), RECOVERY_NOT_IDENTIFIED);
    fake_put_text(&world.fake, ROOT "/N003", "a file where the town folder should be");
    CHECK_EQ(recovery_record(&world.env, STATE, BASE, "userdata", "N003"), RECOVERY_NOT_IDENTIFIED);
    world.fail_hash = true;
    put_package(&world, "N004", "N004_Neighborhood.package", "x");
    CHECK_EQ(recovery_record(&world.env, STATE, BASE, "userdata", "N004"), RECOVERY_IO_ERROR);
    fake_free(&world.fake);
}

static void check_case_insensitive_match_and_ambiguous_path(void) /* rows R27 R28 */
{
    struct world world;
    struct recovery_entry entry;
    world_init(&world);
    put_package(&world, "N001", "N001_Neighborhood.package", "x");
    CHECK_EQ(recovery_record(&world.env, STATE, BASE, "userdata", "n001_neighborhood.PACKAGE"), RECOVERY_OK);
    recovery_load(&world.env, STATE, BASE, &entry);
    CHECK_EQ(strcmp(entry.folder, "N001"), 0);                         /* the real names are recorded */
    CHECK_EQ(strcmp(entry.package, "N001_Neighborhood.package"), 0);
    put_package(&world, "n001", "n001_Neighborhood.package", "y");
    CHECK_EQ(recovery_record(&world.env, STATE, BASE, "userdata", "N001"), RECOVERY_AMBIGUOUS_PATH);
    fake_free(&world.fake);
}

static void check_record_content_and_failures(void) /* rows R29..R31 */
{
    struct world world;
    world_init(&world);
    put_package(&world, "N001", "N001_Neighborhood.package", "data");
    CHECK_EQ(recovery_record(&world.env, STATE, BASE, "userdata", "N001"), RECOVERY_OK);
    CHECK_EQ(world.fake.writes, 1);
    CHECK(strncmp(fake_find(&world.fake, RECORD)->data,
                  "profile=userdata\npackage=N001_Neighborhood.package\nfolder=N001\n"
                  "token=00000001-0000-4000-8000-000000000000\nsha256=", 113) == 0);
    CHECK_EQ(fake_find(&world.fake, RECORD)->length, strlen("profile=userdata\npackage=N001_Neighborhood.package\n"
             "folder=N001\ntoken=00000001-0000-4000-8000-000000000000\nsha256=") + 64 + 1);
    char before[600];
    snprintf(before, sizeof before, "%s", fake_find(&world.fake, RECORD)->data);
    world.fake.fail_write = true;
    CHECK_EQ(recovery_record(&world.env, STATE, BASE, "userdata", "N001"), RECOVERY_IO_ERROR);
    CHECK_EQ(strcmp(fake_find(&world.fake, RECORD)->data, before), 0);  /* the old record stays */
    fake_free(&world.fake);
}

static void put_record(struct world *world, const char *text)
{
    fake_put_text(&world->fake, RECORD, text);
}

#define GOOD_TOKEN "00000001-0000-4000-8000-000000000000"
#define GOOD_HASH "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"

static void check_load_validation(void) /* rows R32..R44 */
{
    struct world world;
    struct recovery_entry entry;
    static char big[8192 + 16];
    world_init(&world);
    put_package(&world, "N001", "N001_Neighborhood.package", "data");
    CHECK_EQ(recovery_load(&world.env, STATE, BASE, &entry), RECOVERY_NO_RECORD);
    put_record(&world, "profile=userdata\npackage=N001_Neighborhood.package\nfolder=N001\ntoken=" GOOD_TOKEN "\nsha256=" GOOD_HASH "\n");
    CHECK_EQ(recovery_load(&world.env, STATE, BASE, &entry), RECOVERY_OK);
    put_record(&world, "profile=userdata\r\npackage=N001_Neighborhood.package\r\nfolder=N001\r\ntoken=" GOOD_TOKEN "\r\nsha256=missing\r\nfuture=1\r\n");
    CHECK_EQ(recovery_load(&world.env, STATE, BASE, &entry), RECOVERY_OK);   /* CRLF, unknown key, "missing" */
    put_record(&world, "profile=userdata\nprofile=userdata-bad/\npackage=N001_Neighborhood.package\nfolder=N001\ntoken=" GOOD_TOKEN "\nsha256=missing\n");
    CHECK_EQ(recovery_load(&world.env, STATE, BASE, &entry), RECOVERY_INVALID_RECORD); /* last duplicate wins */
    static const char *const broken[] = {
        "profile=userdata\npackage=N001_Neighborhood.package\nfolder=N001\ntoken=short\nsha256=missing\n",
        "profile=userdata\npackage=N001_Neighborhood.package\nfolder=N001\ntoken=" GOOD_TOKEN "\nsha256=0123\n",
        "profile=userdata\npackage=N001_Neighborhood.package\nfolder=N001\ntoken=" GOOD_TOKEN "\nsha256=" GOOD_HASH "0\n",
        "profile=userdata\npackage=N001_Neighborhood.package\nfolder=N001\ntoken=" GOOD_TOKEN "\nsha256=0123456789ABCDEF0123456789abcdef0123456789abcdef0123456789abcdef\n",
        "profile=userdata\npackage=N002_Neighborhood.package\nfolder=N001\ntoken=" GOOD_TOKEN "\nsha256=missing\n",
        "profile=userdata\npackage=N001_Other.package\nfolder=N001\ntoken=" GOOD_TOKEN "\nsha256=missing\n",
        "profile=other\npackage=N001_Neighborhood.package\nfolder=N001\ntoken=" GOOD_TOKEN "\nsha256=missing\n",
        "package=N001_Neighborhood.package\nfolder=N001\ntoken=" GOOD_TOKEN "\nsha256=missing\n",
        "profile=userdata\npackage=N001_Neighborhood.package\nfolder=N009\ntoken=" GOOD_TOKEN "\nsha256=missing\n",
        "profile=userdata\npackage=N001_Neighborhood.package\nfolder=../N001\ntoken=" GOOD_TOKEN "\nsha256=missing\n",
        "", "garbage"};
    for (size_t index = 0; index < sizeof broken / sizeof broken[0]; ++index) {
        put_record(&world, broken[index]);
        CHECK_EQ(recovery_load(&world.env, STATE, BASE, &entry), RECOVERY_INVALID_RECORD);
    }
    memset(big, ' ', sizeof big);
    memcpy(big, "profile=userdata\npackage=N001_Neighborhood.package\nfolder=N001\ntoken=" GOOD_TOKEN "\nsha256=missing\n", 121);
    fake_put(&world.fake, RECORD, big, 8192);
    CHECK_EQ(recovery_load(&world.env, STATE, BASE, &entry), RECOVERY_OK);        /* exactly 8192 */
    fake_put(&world.fake, RECORD, big, 8193);
    CHECK_EQ(recovery_load(&world.env, STATE, BASE, &entry), RECOVERY_INVALID_RECORD);
    fake_put(&world.fake, RECORD, "profile=userdata\n\0x", 19);
    CHECK_EQ(recovery_load(&world.env, STATE, BASE, &entry), RECOVERY_INVALID_RECORD);
    world.fake.fail_read = true;
    CHECK_EQ(recovery_load(&world.env, STATE, BASE, &entry), RECOVERY_IO_ERROR);
    fake_free(&world.fake);
}

static void check_destination_plan(void) /* rows R45 R46 */
{
    struct world world;
    struct recovery_entry entry;
    struct recovery_destination destination;
    world_init(&world);
    put_package(&world, "N001", "N001_Neighborhood.package", "data");
    recovery_record(&world.env, STATE, BASE, "userdata", "N001");
    recovery_load(&world.env, STATE, BASE, &entry);
    CHECK_EQ(recovery_plan(&world.env, &entry, false, &destination), RECOVERY_OK);
    CHECK_EQ(strcmp(destination.batch_name, "N001-1700000000123-00000002"), 0);
    CHECK_EQ(strcmp(destination.leaf_name, "N001_Neighborhood.package"), 0);
    CHECK_EQ(strcmp(destination.path, BASE "/userdata/Recovery/N001-1700000000123-00000002/N001_Neighborhood.package"), 0);
    CHECK_EQ(recovery_plan(&world.env, &entry, true, &destination), RECOVERY_OK);
    CHECK_EQ(strcmp(destination.leaf_name, "N001"), 0);
    CHECK_EQ(strcmp(destination.batch_name, "N001-1700000000123-00000003"), 0);  /* a fresh uuid each time */
    CHECK(fake_find(&world.fake, BASE "/userdata/Recovery") == NULL);            /* planning creates nothing */
    CHECK_EQ(recovery_plan(&world.env, NULL, true, &destination), RECOVERY_BAD_ARGUMENT);
    fake_free(&world.fake);
}

static void plan_for(struct world *world, bool whole, struct recovery_entry *entry, struct recovery_destination *destination)
{
    recovery_load(&world->env, STATE, BASE, entry);
    recovery_plan(&world->env, entry, whole, destination);
}

static void check_move_package_and_town(void) /* rows R47..R50 */
{
    struct world world;
    struct recovery_entry entry;
    struct recovery_destination destination;
    world_init(&world);
    put_package(&world, "N001", "N001_Neighborhood.package", "data");
    put_package(&world, "N001", "extra.bin", "more");
    recovery_record(&world.env, STATE, BASE, "userdata", "N001");
    plan_for(&world, false, &entry, &destination);
    CHECK_EQ(recovery_move(&world.env, STATE, BASE, &entry, false, &destination), RECOVERY_OK);
    CHECK(fake_find(&world.fake, ROOT "/N001/N001_Neighborhood.package") == NULL);
    CHECK_EQ(strcmp(fake_find(&world.fake, destination.path)->data, "data"), 0);
    CHECK(fake_find(&world.fake, ROOT "/N001/extra.bin") != NULL);               /* only the package moved */
    CHECK(fake_find(&world.fake, RECORD) == NULL);                               /* the record is consumed */
    CHECK_EQ(recovery_move(&world.env, STATE, BASE, &entry, false, &destination), RECOVERY_NO_RECORD);
    recovery_record(&world.env, STATE, BASE, "userdata", "N001");
    plan_for(&world, true, &entry, &destination);
    CHECK_EQ(recovery_move(&world.env, STATE, BASE, &entry, true, &destination), RECOVERY_OK);
    CHECK(fake_find(&world.fake, ROOT "/N001") == NULL);
    CHECK(fake_find(&world.fake, destination.path) != NULL);
    char moved_extra[RECOVERY_PATH_BYTES + 16];
    snprintf(moved_extra, sizeof moved_extra, "%s/extra.bin", destination.path);
    CHECK_EQ(strcmp(fake_find(&world.fake, moved_extra)->data, "more"), 0);
    fake_free(&world.fake);
}

static void check_move_refuses_changes(void) /* rows R51..R56 */
{
    struct world world;
    struct recovery_entry entry;
    struct recovery_destination destination;
    world_init(&world);
    put_package(&world, "N001", "N001_Neighborhood.package", "data");
    recovery_record(&world.env, STATE, BASE, "userdata", "N001");
    plan_for(&world, false, &entry, &destination);
    put_package(&world, "N001", "N001_Neighborhood.package", "edited by the game");
    CHECK_EQ(recovery_move(&world.env, STATE, BASE, &entry, false, &destination), RECOVERY_CHANGED);
    CHECK(fake_find(&world.fake, ROOT "/N001/N001_Neighborhood.package") != NULL);
    CHECK_EQ(world.fake.moves, 0);
    CHECK(fake_find(&world.fake, BASE "/userdata/Recovery") == NULL);          /* nothing created */
    recovery_record(&world.env, STATE, BASE, "userdata", "N001");               /* a newer record: new token */
    CHECK_EQ(recovery_move(&world.env, STATE, BASE, &entry, false, &destination), RECOVERY_CHANGED);
    fake_remove(&world.fake, ROOT "/N001/N001_Neighborhood.package");
    recovery_record(&world.env, STATE, BASE, "userdata", "N001");
    plan_for(&world, false, &entry, &destination);
    CHECK_EQ(recovery_move(&world.env, STATE, BASE, &entry, false, &destination), RECOVERY_ALREADY_MISSING);
    plan_for(&world, true, &entry, &destination);
    CHECK_EQ(recovery_move(&world.env, STATE, BASE, &entry, true, &destination), RECOVERY_OK); /* the town can still go */
    fake_free(&world.fake);
}

static void check_move_hash_failure_and_arguments(void) /* rows R57 R58 */
{
    struct world world;
    struct recovery_entry entry;
    struct recovery_destination destination;
    world_init(&world);
    put_package(&world, "N001", "N001_Neighborhood.package", "data");
    recovery_record(&world.env, STATE, BASE, "userdata", "N001");
    plan_for(&world, false, &entry, &destination);
    world.fail_hash = true;
    CHECK_EQ(recovery_move(&world.env, STATE, BASE, &entry, false, &destination), RECOVERY_IO_ERROR);
    world.fail_hash = false;
    CHECK_EQ(recovery_move(NULL, STATE, BASE, &entry, false, &destination), RECOVERY_BAD_ARGUMENT);
    CHECK_EQ(recovery_move(&world.env, STATE, BASE, NULL, false, &destination), RECOVERY_BAD_ARGUMENT);
    CHECK_EQ(recovery_move(&world.env, STATE, BASE, &entry, false, NULL), RECOVERY_BAD_ARGUMENT);
    CHECK_EQ(recovery_move(&world.env, NULL, BASE, &entry, false, &destination), RECOVERY_BAD_ARGUMENT);
    fake_free(&world.fake);
}

static void check_invalid_destinations(void) /* rows R59..R64 */
{
    struct world world;
    struct recovery_entry entry;
    struct recovery_destination good, bad;
    world_init(&world);
    put_package(&world, "N001", "N001_Neighborhood.package", "data");
    recovery_record(&world.env, STATE, BASE, "userdata", "N001");
    plan_for(&world, false, &entry, &good);
    static const char *const batches[] = {"", "N001-", "N002-1-aaaaaaaa", "N001-1/../x", "N001-1-..", "../N001-1-a", "N001-1 2-a"};
    for (size_t index = 0; index < sizeof batches / sizeof batches[0]; ++index) {
        bad = good;
        snprintf(bad.batch_name, sizeof bad.batch_name, "%s", batches[index]);
        CHECK_EQ(recovery_move(&world.env, STATE, BASE, &entry, false, &bad), RECOVERY_INVALID_DESTINATION);
    }
    bad = good;
    snprintf(bad.leaf_name, sizeof bad.leaf_name, "other.package");
    CHECK_EQ(recovery_move(&world.env, STATE, BASE, &entry, false, &bad), RECOVERY_INVALID_DESTINATION);
    bad = good;
    snprintf(bad.path, sizeof bad.path, "%s", "sdmc:/elsewhere/N001_Neighborhood.package");
    CHECK_EQ(recovery_move(&world.env, STATE, BASE, &entry, false, &bad), RECOVERY_INVALID_DESTINATION);
    CHECK_EQ(recovery_move(&world.env, STATE, BASE, &entry, true, &good), RECOVERY_INVALID_DESTINATION); /* leaf is for a package */
    CHECK_EQ(world.fake.moves, 0);
    CHECK(fake_find(&world.fake, BASE "/userdata/Recovery") == NULL);
    fake_free(&world.fake);
}

static void check_move_failures_roll_back(void) /* rows R65..R69 */
{
    struct world world;
    struct recovery_entry entry;
    struct recovery_destination destination;
    world_init(&world);
    put_package(&world, "N001", "N001_Neighborhood.package", "data");
    recovery_record(&world.env, STATE, BASE, "userdata", "N001");
    plan_for(&world, false, &entry, &destination);
    world.fake.fail_move = true;
    CHECK_EQ(recovery_move(&world.env, STATE, BASE, &entry, false, &destination), RECOVERY_IO_ERROR);
    CHECK(fake_find(&world.fake, destination.batch_path) == NULL);              /* empty batch removed */
    CHECK(fake_find(&world.fake, ROOT "/N001/N001_Neighborhood.package") != NULL);
    CHECK(fake_find(&world.fake, RECORD) != NULL);                              /* record kept for a retry */
    world.fake.fail_move = false;
    world.fake.fail_make_directories = true;
    CHECK_EQ(recovery_move(&world.env, STATE, BASE, &entry, false, &destination), RECOVERY_IO_ERROR);
    world.fake.fail_make_directories = false;
    fake_put_text(&world.fake, BASE "/userdata/Recovery/keep.txt", "x");       /* a pre-existing batch collides */
    fake_put_text(&world.fake, destination.batch_path, "");
    CHECK_EQ(recovery_move(&world.env, STATE, BASE, &entry, false, &destination), RECOVERY_IO_ERROR);
    CHECK(fake_find(&world.fake, ROOT "/N001/N001_Neighborhood.package") != NULL);
    fake_remove(&world.fake, destination.batch_path);
    world.fake.fail_remove = true;
    CHECK_EQ(recovery_move(&world.env, STATE, BASE, &entry, false, &destination), RECOVERY_MOVED_MARKER_KEPT);
    CHECK(fake_find(&world.fake, destination.path) != NULL);                    /* moved all the same */
    CHECK(fake_find(&world.fake, RECORD) != NULL);
    fake_free(&world.fake);
}

static void check_clear_and_long_paths(void) /* rows R70..R73 */
{
    struct world world;
    char long_base[600];
    world_init(&world);
    CHECK_EQ(recovery_clear(&world.env, STATE), RECOVERY_OK);                   /* absent is fine */
    put_record(&world, "x");
    CHECK_EQ(recovery_clear(&world.env, STATE), RECOVERY_OK);
    CHECK(fake_find(&world.fake, RECORD) == NULL);
    put_record(&world, "x");
    world.fake.fail_remove = true;
    CHECK_EQ(recovery_clear(&world.env, STATE), RECOVERY_IO_ERROR);
    CHECK_EQ(recovery_clear(&world.env, NULL), RECOVERY_BAD_ARGUMENT);
    memset(long_base, 'b', sizeof long_base - 1);
    long_base[sizeof long_base - 1] = '\0';
    CHECK_EQ(recovery_record(&world.env, STATE, long_base, "userdata", "N001"), RECOVERY_PATH_TOO_LONG);
    CHECK_EQ(recovery_record(&world.env, long_base, BASE, "userdata", "N001"), RECOVERY_NOT_IDENTIFIED);
    fake_free(&world.fake);
}

int main(void)
{
    check_profile_names();
    check_scoring_and_ambiguity();
    check_unidentified_and_limits();
    check_package_name_forms();
    check_missing_package_and_directory_cases();
    check_case_insensitive_match_and_ambiguous_path();
    check_record_content_and_failures();
    check_load_validation();
    check_destination_plan();
    check_move_package_and_town();
    check_move_refuses_changes();
    check_move_hash_failure_and_arguments();
    check_invalid_destinations();
    check_move_failures_roll_back();
    check_clear_and_long_paths();
    return check_finish("neighborhood_recovery");
}
