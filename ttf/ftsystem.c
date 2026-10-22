/**
 * @file ftsystem.c
 * @brief FreeType system interface for htmlttf.gadget.
 *
 * Memory through ftlibc.c (exec), no file streams: the gadget loads the
 * font files itself (in the application's context) and opens the faces
 * with FT_New_Memory_Face(), so FreeType never does I/O - important,
 * because glyphs may be rendered on intuition's input.device task.
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#include <ft2build.h>
#include FT_CONFIG_CONFIG_H
#include FT_INTERNAL_DEBUG_H
#include FT_INTERNAL_STREAM_H
#include FT_SYSTEM_H
#include FT_ERRORS_H
#include FT_TYPES_H

/**
 * @brief FreeType's allocation hook.
 * @param memory The memory object (unused).
 * @param size Size in bytes.
 * @return The memory, or NULL.
 */
static void *ft_alloc(FT_Memory memory, long size)
{
    (void)memory;
    return ftl_malloc(size);
}

/**
 * @brief FreeType's reallocation hook.
 * @param memory The memory object (unused).
 * @param cur_size The current size (unused, ftl_realloc() knows it).
 * @param new_size The new size.
 * @param block The memory.
 * @return The memory (maybe moved), or NULL.
 */
static void *ft_realloc(FT_Memory memory, long cur_size, long new_size, void *block)
{
    (void)memory; (void)cur_size;
    return ftl_realloc(block, new_size);
}

/**
 * @brief FreeType's free hook.
 * @param memory The memory object (unused).
 * @param block The memory.
 */
static void ft_free(FT_Memory memory, void *block)
{
    (void)memory;
    ftl_free(block);
}

/**
 * @brief Open a font file as a stream: always fails, the gadget opens
 *        faces from memory only.
 * @param stream The stream (unused).
 * @param filepathname The file (unused).
 * @return FT_Err_Cannot_Open_Resource.
 */
FT_BASE_DEF( FT_Error )
FT_Stream_Open( FT_Stream stream, const char *filepathname )
{
    (void)stream; (void)filepathname;
    return FT_Err_Cannot_Open_Resource;
}

/**
 * @brief Create FreeType's memory object with the ftlibc.c allocator.
 * @return The object, or NULL if there is no memory.
 */
FT_BASE_DEF( FT_Memory )
FT_New_Memory( void )
{
    FT_Memory memory = (FT_Memory)ftl_malloc(sizeof(*memory));
    if (memory) {
        memory->user = 0;
        memory->alloc = ft_alloc;
        memory->realloc = ft_realloc;
        memory->free = ft_free;
    }
    return memory;
}

/**
 * @brief Free FreeType's memory object.
 * @param memory The object.
 */
FT_BASE_DEF( void )
FT_Done_Memory( FT_Memory memory )
{
    ftl_free(memory);
}
