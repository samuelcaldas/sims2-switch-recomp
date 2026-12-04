/* file_system: completeness check for the interface table. See file_system.h. */
#include "file_system.h"

bool file_system_is_complete(const struct file_system *files)
{
    if (files == NULL)
        return false;
    return files->read_file != NULL && files->write_atomic != NULL && files->make_directories != NULL
        && files->move_file != NULL && files->remove_file != NULL && files->list_directory != NULL
        && files->kind_of != NULL;
}
