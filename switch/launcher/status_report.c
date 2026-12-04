#include "status_report.h"
#include <stdio.h>

static const char *file_message(enum launcher_file_status status)
{
    switch (status) {
    case LAUNCHER_FILE_OK: return "OK";
    case LAUNCHER_FILE_MISSING: return "missing / ausente";
    case LAUNCHER_FILE_EMPTY: return "empty / vazio";
    case LAUNCHER_FILE_OVERSIZE: return "too large / grande demais";
    case LAUNCHER_FILE_HASH: return "SHA-256 mismatch / SHA-256 divergente";
    case LAUNCHER_FILE_IO: return "read error / erro de leitura";
    case LAUNCHER_ARCHIVE_MISSING: return "ZIP missing / ZIP ausente";
    }
    return "unknown error / erro desconhecido";
}

size_t launcher_status_report(const struct launcher_preflight *result, char *text, size_t capacity)
{
    const char *edition = result->unsupported_edition ? " (unsupported / sem suporte)" : "";
    int size = snprintf(text, capacity,
        "Startup blocked / Inicialização bloqueada\n"
        "Edition / Edição: %s%s\n"
        "Data / Dados: %s\n"
        "%s: %s\n%s: %s\n",
        result->config.edition, edition, result->config.data == LAUNCHER_ZIP ? "game.zip" : "game/",
        legacy_requirements[0].path, file_message(result->files[0]),
        legacy_requirements[1].path, file_message(result->files[1]));
    return size >= 0 && (size_t)size < capacity ? (size_t)size : 0;
}
