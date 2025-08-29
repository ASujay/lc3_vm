#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#if defined(_WIN32) || defined(_WIN64)
#include <Windows.h>
#include <conio.h>

#else
// This here is for macos, linux and unix
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/termios.h>
#include <sys/mman.h>

#endif

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;

typedef int8_t i8;
typedef int16_t i16;
typedef int32_t i32;
typedef int64_t i64;

// Forward declaration
u16 swap16(u16 x);
u16 check_key(void);

#define MEMORY_MAX (1 << 16)
u16 memory[MEMORY_MAX];             // 65536 memory locations

// Registers
enum {
    R_R0 = 0,
    R_R1,
    R_R2,
    R_R3,
    R_R4,
    R_R5,
    R_R6,
    R_R7,
    R_PC,
    R_COND,
    R_COUNT,
};

u16 reg[R_COUNT];

// OpCodes
enum {
    OP_BR = 0,      // BRANCH
    OP_ADD,         // ADD
    OP_LD,          // LOAD
    OP_ST,          // STORE
    OP_JSR,         // JUMP REGISTER
    OP_AND,         // BITWISE AND
    OP_LDR,         // LOAD REGISTER
    OP_STR,         // STORE REGISTER
    OP_RTI,         // UNUSED
    OP_NOT,         // BITWISE NOT
    OP_LDI,         // LOAD INDIRECT
    OP_STI,         // STORE INDIRECT
    OP_JMP,         // JUMP
    OP_RES,         // RESERVED(UNUSED)
    OP_LEA,         // LOAD EFFECTIVE ADDRESS
    OP_TRAP,        // EXECUTE TRAP
};

// Condition flags
// The R_COND register stores the condition flag which gives information
// about the recently  executed instruction
// This allows programs to check for conditions like
// if(x > 0) { ... }
// LC3 have 3 types of flags
enum {
    FL_POS = 1 << 0,            // P
    FL_ZRO = 1 << 1,            // Z
    FL_NEG = 1 << 2,            // N
};

// TRAP Codes
enum {
    TRAP_GETC = 0x20,           // get character from keyboard, not echoed onto the terminal
    TRAP_OUT = 0x21,            // output a character
    TRAP_PUTS = 0x22,           // output a word string
    TRAP_IN = 0x23,             // get character from keyboard, echoed onto the terminal
    TRAP_PUTSP = 0x24,          // output a byte string
    TRAP_HALT = 0x25,           // halt the program
};

// MEMORY MAPPED REGISTERS
enum {
    MR_KBSR = 0xFE00,           // keyboard status
    MR_KBDR = 0xFE02,           // keyboard data
};


// utility functions
void mem_write(u16 address, u16 val){
    memory[address] = val;
}

u16 mem_read(u16 address){
    if(address == MR_KBSR) {
        if(check_key()) {
            memory[MR_KBSR] = (1 << 15);
            memory[MR_KBDR] = getchar();
        } else {
            memory[MR_KBSR] = 0;
        }
    }
    return memory[address];
}

u16 sign_extend(u16 x, i32 bit_count){
    if((x >> (bit_count - 1)) & 1) {
        x |= (0xFFFF << bit_count);
    }

    return x;
}

void update_flags(u16 r){
    if(reg[r] == 0){
        reg[R_COND] = FL_ZRO;
    } else if(reg[r] >> 15){
        // A 1 in the leftmost position means negative number
        reg[R_COND] = FL_NEG;
    } else {
        reg[R_COND] = FL_POS;
    }
}

void read_image_file(FILE *file) {
    u16 origin;
    fread(&origin, sizeof(origin), 1, file);
    origin = swap16(origin);

    u16 max_read = MEMORY_MAX - origin;
    u16* p = memory + origin;
    size_t read = fread(p, sizeof(u16), max_read, file);
    // swap to little endian
    while(read-- > 0) { 
        *p = swap16(*p);
        ++p;
    }

}

int read_image(const char *image_path) {
    printf("%s\n", image_path);
    FILE* file = fopen(image_path, "rb");
    if(!file) return 0;
    read_image_file(file);
    fclose(file);
    return 1;
}

u16 swap16(u16 x) {
    return (x << 8) | (x >> 8);
}

#if defined(_WIN32) || defined(_WIN64)

#else 
struct termios original_tio;

void disable_input_buffering(void) {
    tcgetattr(STDIN_FILENO, &original_tio);
    struct termios new_tio = original_tio;
    new_tio.c_lflag &= ~ICANON & ~ECHO;
    tcsetattr(STDIN_FILENO, TCSANOW, &new_tio);
}

void restore_input_buffering(void) {
    tcsetattr(STDIN_FILENO, TCSANOW, &original_tio);
}

u16 check_key(void){
    fd_set readfds;
    FD_ZERO(&readfds);
    FD_SET(STDIN_FILENO, &readfds);

    struct timeval timeout;
    timeout.tv_sec = 0;
    timeout.tv_usec = 0;
    return select(1, &readfds, NULL, NULL, &timeout) != 0;
}

#endif

void handle_interrupt(int signal) {
    restore_input_buffering();
    printf("\n");
    exit(-2);
}

int main(int argc, char **argv){
    if(argc < 2) {
        printf("lc3 [image-file] ...\n");
        exit(2);
    }

    for(int j = 1; j < argc; j++) {
        if(!read_image(argv[j])) {
            printf("failed to load image: %s\n", argv[j]);
            exit(1);
        }
    }

    signal(SIGINT, handle_interrupt);
    disable_input_buffering();

    // since at any time exactly one condition flag must be set, we set it to be zero flag
    reg[R_COND] = FL_ZRO;
    
    enum {PC_START = 0x3000};
    reg[R_PC] = PC_START;
    
    bool running = true;
    while(running){
        // FETCH
        u16 instr = mem_read(reg[R_PC]++);
        u16 op = instr >> 12;
        switch(op){
            case OP_ADD: {
                // destination register
                u16 r0 = (instr >> 9) & 0x7;        // 0x7 = 0000 0000 0000 0111
                // Register containing the first number
                u16 r1 = (instr >> 6) & 0x7;
                // check if in immediate mode
                u16 imm_flag = (instr >> 5) & 0x1;
                if(imm_flag){
                    u16 imm5 = sign_extend(instr & 0x1F, 5);
                    reg[r0] = reg[r1] + imm5;
                } else {
                    u16 r2 = instr & 0x7;
                    reg[r0] = reg[r1] + reg[r2];
                }
                update_flags(r0);
            }
            break;
            case OP_AND: {
                u16 r0 = (instr >> 9) & 0x7;
                u16 r1 = (instr >> 6) & 0x7;
                u16 imm_flag = (instr >> 5) & 0x1;
                if(imm_flag){
                    u16 imm5 = sign_extend(instr & 0x15, 5);
                    reg[r0] = reg[r1] & imm5;
                } else {
                    u16 r2 = instr & 0x7;
                    reg[r0] = reg[r1] & reg[r2];
                }
                update_flags(r0);
            }
            break;
            case OP_NOT: {
                u16 r0 = (instr >> 9) & 0x7;
                u16 r1 = (instr >> 6) & 0x7; 
                reg[r0] = ~reg[r1];
                update_flags(r0);
            }
            break;
            case OP_BR: {
                u16 pc_offset = sign_extend(instr & 0x1FF, 9);
                u16 cond_flag = (instr >> 9) & 0x7;
                if(cond_flag & reg[R_COND]){
                    reg[R_PC] += pc_offset;
                }
            }
            break;
            case OP_JMP: {
                u16 r1 = (instr >> 6) & 0x7;
                reg[R_PC] = reg[r1];
            }
            break;
            case OP_JSR: {
                u16 long_flag = (instr >> 11) & 1;
                reg[R_R7] = reg[R_PC];
                if(long_flag) {
                    u16 long_pc_offset = sign_extend(instr & 0x7FF, 11);
                    reg[R_PC] += long_pc_offset;
                } else {
                    u16 r1 = (instr >> 6) & 0x7;
                    reg[R_PC] = reg[r1];
                }
            }
            break;
            case OP_LD: {
                u16 r0 = (instr >> 9) & 0x7;
                u16 pc_offset = sign_extend(instr & 0x1FF, 9);
                reg[r0] = mem_read(reg[R_PC] + pc_offset);
                update_flags(r0);
            }
            break;
            case OP_LDI: {
                u16 r0 = (instr >> 9) & 0x7;
                u16 pc_offset = sign_extend(instr & 0x1FF, 9);
                reg[r0] = mem_read(mem_read(reg[R_PC] + pc_offset));
                update_flags(r0);
            }
            break;
            case OP_LDR: {
                u16 r0 = (instr >> 9) & 0x7;
                u16 r1 = (instr >> 6) & 0x7;
                u16 offset = sign_extend(instr & 0x3F, 6);
                reg[r0] = mem_read(reg[r1] + offset);
                update_flags(r0);
            }
            break;
            case OP_LEA: {
                u16 r0 = (instr >> 9) & 0x7;
                u16 pc_offset = sign_extend(instr & 0x1FF, 9);
                reg[r0] = reg[R_PC] + pc_offset;
                update_flags(r0);
            }       
            break;
            case OP_ST: {
                u16 r0 = (instr >> 9) & 0x7;
                u16 pc_offset = sign_extend(instr & 0x1FF, 9);
                mem_write(reg[R_PC] + pc_offset, reg[r0]);
            }
            break;
            case OP_STI: {
                u16 r0 = (instr >> 9) & 0x7;
                u16 pc_offset = sign_extend(instr & 0x1FF, 9);
                mem_write(mem_read(reg[R_PC] + pc_offset), reg[r0]);
            }
            break;
            case OP_STR: {
                u16 r0 = (instr >> 9) & 0x7;
                u16 r1 = (instr >> 6) & 0x7;
                u16 offset = sign_extend(instr & 0x3F, 6);
                mem_write(reg[r1] + offset, reg[r0]);
            }
            break;
            case OP_TRAP: {
                reg[R_R7] = reg[R_PC];
                switch(instr & 0xFF) {
                    case TRAP_GETC: {
                        reg[R_R0] = (u16)getchar();
                        update_flags(R_R0);
                    }
                    break;
                    case TRAP_OUT: {
                        putc((char)reg[R_R0], stdout);
                        update_flags(R_R0);
                    }
                    break;
                    case TRAP_PUTS: {
                        u16 *c = memory + reg[R_R0];
                        while(*c) {
                            putc((char)*c, stdout);
                            ++c;
                        }
                        fflush(stdout);
                    }
                    break;
                    case TRAP_IN: {
                        printf("Enter a character: ");
                        char c = getchar();
                        putc(c, stdout);
                        fflush(stdout);
                        reg[R_R0] = (u16)c;
                        update_flags(R_R0);
                    }
                    break;
                    case TRAP_PUTSP: {
                        u16 *c = memory + reg[R_R0];
                        while(*c){
                            char char1 = (*c) & 0xFF;
                            putc(char1, stdout);
                            char char2 = (*c) >> 8;
                            if(char2) putc(char2, stdout);
                            ++c;
                        }
                        fflush(stdout);
                    }
                    break;
                    case TRAP_HALT: {
                        puts("HALT");
                        fflush(stdout);
                        running = false;
                    }
                    break;
                }
            }    
            break;
            case OP_RTI:
            case OP_RES:
            default:
                // BAD CODE
                break;
        }
    }

    restore_input_buffering();
    return 0;
}
