#ifndef UID_H
#define UID_H

#define UID_STRING_SIZE 25u

/* Factory-programmed 96-bit chip number as 24 hexadecimal digits. */
void uid_string(char out[UID_STRING_SIZE]);

#endif
