/**
 * @file ftlibc.h
 * @brief C library replacement for FreeType inside htmlttf.gadget.
 *
 * The gadget is a shared library without C runtime; FreeType gets these
 * minimal functions (ttf/ftlibc.c) instead of the ANSI C library.
 */
#ifndef __FTSTDLIB_H__
#define __FTSTDLIB_H__              /**< FreeType's guard: replaces its ftstdlib.h */

#include <stddef.h>
#include <limits.h>
#include <stdarg.h>

#define ft_ptrdiff_t  ptrdiff_t     /**< type of pointer differences */

#define FT_CHAR_BIT   CHAR_BIT      /**< bits of a char */
#define FT_INT_MAX    INT_MAX       /**< largest int */
#define FT_UINT_MAX   UINT_MAX      /**< largest unsigned int */
#define FT_ULONG_MAX  ULONG_MAX     /**< largest unsigned long */

/**
 * @brief Find a byte in memory, as memchr().
 * @param s The memory.
 * @param c The byte.
 * @param n Its size.
 * @return Pointer to the byte, or NULL.
 */
void  *ftl_memchr(const void *s, int c, size_t n);
/**
 * @brief Compare memory, as memcmp().
 * @param a First area.
 * @param b Second area.
 * @param n Number of bytes.
 * @return Less than, equal to or greater than 0.
 */
int    ftl_memcmp(const void *a, const void *b, size_t n);
/**
 * @brief Copy memory, as memcpy().
 * @param d Destination.
 * @param s Source.
 * @param n Number of bytes.
 * @return @p d.
 */
void  *ftl_memcpy(void *d, const void *s, size_t n);
/**
 * @brief Copy memory that may overlap, as memmove().
 * @param d Destination.
 * @param s Source.
 * @param n Number of bytes.
 * @return @p d.
 */
void  *ftl_memmove(void *d, const void *s, size_t n);
/**
 * @brief Fill memory, as memset().
 * @param d Destination.
 * @param c Byte value.
 * @param n Number of bytes.
 * @return @p d.
 */
void  *ftl_memset(void *d, int c, size_t n);
/**
 * @brief Append a string, as strcat().
 * @param d Destination.
 * @param s String to append.
 * @return @p d.
 */
char  *ftl_strcat(char *d, const char *s);
/**
 * @brief Compare strings, as strcmp().
 * @param a First string.
 * @param b Second string.
 * @return Less than, equal to or greater than 0.
 */
int    ftl_strcmp(const char *a, const char *b);
/**
 * @brief Copy a string, as strcpy().
 * @param d Destination.
 * @param s Source.
 * @return @p d.
 */
char  *ftl_strcpy(char *d, const char *s);
/**
 * @brief Length of a string, as strlen().
 * @param s The string.
 * @return Its length.
 */
size_t ftl_strlen(const char *s);
/**
 * @brief Compare at most @p n characters, as strncmp().
 * @param a First string.
 * @param b Second string.
 * @param n Most characters to compare.
 * @return Less than, equal to or greater than 0.
 */
int    ftl_strncmp(const char *a, const char *b, size_t n);
/**
 * @brief Copy at most @p n characters, as strncpy().
 * @param d Destination.
 * @param s Source.
 * @param n Size of the destination.
 * @return @p d.
 */
char  *ftl_strncpy(char *d, const char *s, size_t n);
/**
 * @brief Find the last occurrence of a character, as strrchr().
 * @param s The string.
 * @param c The character.
 * @return Pointer to it, or NULL.
 */
char  *ftl_strrchr(const char *s, int c);
/**
 * @brief Find a string in a string, as strstr().
 * @param h The string to search.
 * @param n The string to find.
 * @return Pointer to the first match, or NULL.
 */
char  *ftl_strstr(const char *h, const char *n);
/**
 * @brief Sort an array, as qsort() (a shell sort: FreeType sorts only small
 *        arrays).
 * @param base The array.
 * @param n Number of elements.
 * @param size Size of an element.
 * @param cmp Comparison function.
 */
void   ftl_qsort(void *base, size_t n, size_t size, int (*cmp)(const void *, const void *));
/**
 * @brief Read a decimal number, as atol().
 * @param s The string.
 * @return The number.
 */
long   ftl_atol(const char *s);
/**
 * @brief Absolute value, as labs().
 * @param v The value.
 * @return Its absolute value.
 */
long   ftl_labs(long v);
/**
 * @brief Allocate memory, as malloc(): AllocVec(), safe in every task
 *        context; the size is kept in front of the block for ftl_realloc().
 * @param n Size in bytes.
 * @return The memory, or NULL.
 */
void  *ftl_malloc(size_t n);
/**
 * @brief Allocate zeroed memory, as calloc().
 * @param n Number of elements.
 * @param s Size of an element.
 * @return The memory, or NULL.
 */
void  *ftl_calloc(size_t n, size_t s);
/**
 * @brief Change the size of memory, as realloc().
 * @param p The memory, or NULL.
 * @param n New size in bytes.
 * @return The memory (maybe moved), or NULL; @p p stays valid then.
 */
void  *ftl_realloc(void *p, size_t n);
/**
 * @brief Free memory from ftl_malloc(), as free().
 * @param p The memory (NULL is allowed).
 */
void   ftl_free(void *p);

#define ft_memchr   ftl_memchr      /**< FreeType's ft_memchr() */
#define ft_memcmp   ftl_memcmp      /**< FreeType's ft_memcmp() */
#define ft_memcpy   ftl_memcpy      /**< FreeType's ft_memcpy() */
#define ft_memmove  ftl_memmove     /**< FreeType's ft_memmove() */
#define ft_memset   ftl_memset      /**< FreeType's ft_memset() */
#define ft_strcat   ftl_strcat      /**< FreeType's ft_strcat() */
#define ft_strcmp   ftl_strcmp      /**< FreeType's ft_strcmp() */
#define ft_strcpy   ftl_strcpy      /**< FreeType's ft_strcpy() */
#define ft_strlen   ftl_strlen      /**< FreeType's ft_strlen() */
#define ft_strncmp  ftl_strncmp     /**< FreeType's ft_strncmp() */
#define ft_strncpy  ftl_strncpy     /**< FreeType's ft_strncpy() */
#define ft_strrchr  ftl_strrchr     /**< FreeType's ft_strrchr() */
#define ft_strstr   ftl_strstr      /**< FreeType's ft_strstr() */
#define ft_qsort    ftl_qsort       /**< FreeType's ft_qsort() */
#define ft_atol     ftl_atol        /**< FreeType's ft_atol() */
#define ft_labs     ftl_labs        /**< FreeType's ft_labs() */
#define ft_scalloc  ftl_calloc      /**< FreeType's ft_scalloc() */
#define ft_sfree    ftl_free        /**< FreeType's ft_sfree() */
#define ft_smalloc  ftl_malloc      /**< FreeType's ft_smalloc() */
#define ft_srealloc ftl_realloc     /**< FreeType's ft_srealloc() */

/** @name No stdio
 *  Faces are always opened from memory (FT_New_Memory_Face()), so the
 *  file functions fail; ftsystem.c does not use them. */
/** @{ */
#define FT_FILE     void                    /**< file type, unused */
#define ft_fclose(f)          (0)           /**< closing does nothing */
#define ft_fopen(n, m)        ((void *)0)   /**< opening always fails */
#define ft_fread(b, s, n, f)  (0)           /**< reads nothing */
#define ft_fseek(f, o, w)     (-1)          /**< fails */
#define ft_ftell(f)           (0)           /**< position 0 */
#define ft_sprintf            ftl_sprintf_unused    /**< not available: a use fails to link */
/** @} */

/** Buffer of ftl_setjmp(): d2-d7, a2-a6, the stack pointer and the return address. */
typedef long ftl_jmp_buf[14];

/**
 * @brief Save the registers for ftl_longjmp(), as setjmp() (68k assembler).
 * @param b The buffer.
 * @return 0 when called, the value of ftl_longjmp() when it returns there.
 */
int  ftl_setjmp(ftl_jmp_buf b);

/**
 * @brief Return to the ftl_setjmp() that filled @p b, as longjmp().
 * @param b The buffer.
 * @param v Value ftl_setjmp() returns (0 becomes 1).
 */
void ftl_longjmp(ftl_jmp_buf b, int v) __attribute__((noreturn));

#define ft_jmp_buf     ftl_jmp_buf          /**< FreeType's jmp_buf */
#define ft_longjmp     ftl_longjmp          /**< FreeType's longjmp() */
#define ft_setjmp( b ) ftl_setjmp( *(ftl_jmp_buf *) &(b) )   /**< FreeType's setjmp() */

#endif
