// windows.h and the network headers define short common words as macros; the program uses some of them as names.
// Included again after each Windows header (more than once is fine).
#undef ERROR
#undef IN
#undef OUT
#undef OPTIONAL
#undef CONST
#undef DELETE
#undef near
#undef far
#undef small
#undef interface
#undef min
#undef max
