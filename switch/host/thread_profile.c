#include <stdio.h>
#include <string.h>

#include "thread_profile.h"

void thread_profile_init(struct thread_profile *profile, const struct thread_profile_source *source)
{
    memset(profile, 0, sizeof *profile);
    if (source != NULL)
        profile->source = *source;
}

void thread_profile_routine_name(char *out, size_t capacity, uintptr_t routine, uintptr_t image_base)
{
    if (out == NULL || capacity == 0)
        return;
    if (routine >= image_base)
        snprintf(out, capacity, "t+0x%llx", (unsigned long long)(routine - image_base));
    else
        snprintf(out, capacity, "t@0x%llx", (unsigned long long)routine);
}

static int first_free_slot(const struct thread_profile *profile)
{
    for (unsigned index = 0; index < THREAD_PROFILE_CAPACITY; ++index)
        if (profile->slots[index].state == THREAD_PROFILE_FREE)
            return (int)index;
    return THREAD_PROFILE_NO_SLOT;
}

static void copy_name(struct thread_profile_slot *slot, const char *name)
{
    size_t length = strlen(name);
    length = length < sizeof slot->name ? length : sizeof slot->name - 1;
    memcpy(slot->name, name, length);
    slot->name[length] = '\0';
}

static void name_slot(struct thread_profile *profile, struct thread_profile_slot *slot, const char *name, uintptr_t routine, uintptr_t image_base)
{
    char routine_name[THREAD_PROFILE_NAME_BYTES], numbered[THREAD_PROFILE_NAME_BYTES + 16];
    if (name != NULL && name[0] != '\0') {
        copy_name(slot, name);
        return;
    }
    thread_profile_routine_name(routine_name, sizeof routine_name, routine, image_base);
    ++profile->unnamed;
    snprintf(numbered, sizeof numbered, "%s#%u", routine_name, profile->unnamed);
    copy_name(slot, numbered);
}

int thread_profile_reserve(struct thread_profile *profile, const char *name, uintptr_t routine, uintptr_t image_base)
{
    if (profile == NULL)
        return THREAD_PROFILE_NO_SLOT;
    int index = first_free_slot(profile);
    if (index == THREAD_PROFILE_NO_SLOT) {
        ++profile->refused;
        return THREAD_PROFILE_NO_SLOT;
    }
    struct thread_profile_slot *slot = &profile->slots[index];
    memset(slot, 0, sizeof *slot);
    slot->state = THREAD_PROFILE_RESERVED;
    name_slot(profile, slot, name, routine, image_base);
    return index;
}

static struct thread_profile_slot *slot_at(struct thread_profile *profile, int index)
{
    if (profile == NULL || index < 0 || index >= (int)THREAD_PROFILE_CAPACITY)
        return NULL;
    return &profile->slots[index];
}

void thread_profile_attach(struct thread_profile *profile, int slot, uint32_t handle)
{
    struct thread_profile_slot *target = slot_at(profile, slot);
    if (target == NULL || target->state != THREAD_PROFILE_RESERVED)
        return;
    target->handle = handle;
    target->state = THREAD_PROFILE_LIVE;
}

void thread_profile_release(struct thread_profile *profile, int slot)
{
    struct thread_profile_slot *target = slot_at(profile, slot);
    if (target != NULL)
        memset(target, 0, sizeof *target);
}

unsigned thread_profile_thread_count(const struct thread_profile *profile)
{
    unsigned count = 0;
    for (unsigned index = 0; profile != NULL && index < THREAD_PROFILE_CAPACITY; ++index)
        count += profile->slots[index].state != THREAD_PROFILE_FREE;
    return count;
}
