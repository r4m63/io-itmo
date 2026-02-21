#define SBI_SUCCESS           0
#define SBI_ECALL_0_1_PUTCHAR 0x01
#define SBI_ECALL_0_1_GETCHAR 0x02

#define SBI_EXT_BASE          0x10 // base info
#define SBI_EXT_PMU           0x504D55 // syscall Performance Monitoring Unit
#define SBI_EXT_SRST          0x53525354 // syscall System Reset

#define SBI_EXT_VER           0x00 // base fucntion: get SBI version
#define SBI_EXT_CTR_NUM       0x00 // base fucntion: get count of counters
#define SBI_EXT_CTR_DTLS      0x01 // base fucntion: get info from exact counter 
#define SBI_EXT_SHUTDOWN      0x00 // arg for function System Shutdown 

struct sbiret {
    long error; // a0
    long value; // a1
};

extern char __bss[];
extern char __bss_end[];
extern char __stack_top[];

void putchar(char c) {
    register long a0 __asm__("a0") = c;
    register long a7 __asm__("a7") = SBI_ECALL_0_1_PUTCHAR;
    __asm__ volatile ("ecall" 
        : "+r" (a0) 
        : "r" (a7) 
        : "memory"
    );
}

char getchar(void) {
    register long a0 __asm__("a0");
    register long a7 __asm__("a7") = SBI_ECALL_0_1_GETCHAR;
    long ch;
    do {
        __asm__ volatile ("ecall" 
            : "=r" (a0) 
            : "r" (a7) 
            : "memory"
        );
        ch = a0;
    } while (ch == -1); 
    return (char)ch;
}

void print_string(const char* str) {
    while (*str != '\0') {
        putchar(*str);
        str++;
    }
}

void print_int(long val) {
    // signed prepare
    if (val == 0) { putchar('0'); return; }
    if (val < 0) { putchar('-'); val = -val; }
    
    // собираем в массив, разворачиваем число для вывода 
    char buf[20];
    int i = 0;
    while (val > 0) {
        buf[i++] = (val % 10) + '0';
        val /= 10;
    }
    while (i > 0) {
        putchar(buf[--i]);
    }
}

void print_hex(unsigned long val) {
    print_string("0x");
    if (val == 0) { putchar('0'); return; }
    char buf[16];
    int i = 0;
    while (val > 0) {
        int rem = val % 16;
        buf[i++] = (rem < 10) ? (rem + '0') : (rem - 10 + 'a');
        val /= 16;
    }
    while (i > 0) {
        putchar(buf[--i]);
    }
}

long read_int(void) {
    long res = 0;
    char c;
    while (1) {
        c = getchar();
        if (c == '\r' || c == '\n') { 
            print_string("\r\n");
            break;
        }
        if (c >= '0' && c <= '9') {
            putchar(c);
            res = res * 10 + (c - '0');
        }
    }
    return res;
}

struct sbiret sbi_call(long ext, long fid, long arg0, long arg1, long arg2) {
    register long a0 __asm__("a0") = arg0; // ret
    register long a1 __asm__("a1") = arg1; // ret
    register long a2 __asm__("a2") = arg2; // arg 2
    register long a6 __asm__("a6") = fid; // function in module
    register long a7 __asm__("a7") = ext; // module

    __asm__ volatile (
        "ecall"
        : "+r" (a0), "+r" (a1)       // после ecall: a0=error, a1=value
        : "r" (a2), "r" (a6), "r" (a7)
        : "memory"
    );

    struct sbiret ret;
    ret.error = a0;
    ret.value = a1;
    return ret;
}

void kernel_main(void) {
    for(char *p = __bss; p < __bss_end; p++) {
        *p = 0;
    }

    struct sbiret ret;

    for(;;) {
        print_string("\r\n==================================\r\n");
        print_string("   SBI Control Menu (Variant 1)\r\n");
        print_string("==================================\r\n");
        print_string("1. Get SBI specification version\r\n");
        print_string("2. Get number of counters (PMU)\r\n");
        print_string("3. Get details of a counter\r\n");
        print_string("4. System Shutdown\r\n");
        print_string("Select option: ");

        char choice = getchar();
        putchar(choice);
        print_string("\r\n----------------------------------\r\n");

        switch(choice) {
            case '1':
                ret = sbi_call(SBI_EXT_BASE, SBI_EXT_VER, 0, 0, 0);
                long major = (ret.value >> 24) & 0x7F;
                long minor = ret.value & 0xFFFFFF;
                print_string("SBI Specification Version: ");
                print_int(major);
                putchar('.');
                print_int(minor);
                print_string("\r\n");
                break;

            case '2':
                ret = sbi_call(SBI_EXT_PMU, SBI_EXT_CTR_NUM, 0, 0, 0);
                print_string("Number of available counters: ");
                print_int(ret.value);
                print_string("\r\n");
                break;

            case '3':
                print_string("Enter counter number (e.g. 0): ");
                long ctr_id = read_int();
                
                ret = sbi_call(SBI_EXT_PMU, SBI_EXT_CTR_DTLS, ctr_id, 0, 0);
                if (ret.error == SBI_SUCCESS) {
                    print_string("Counter [");
                    print_int(ctr_id);
                    print_string("] details: ");
                    // print_hex(ret.value);

                    unsigned long xlen = sizeof(long)*8;                    // будет 32
                    unsigned long type = (ret.value >> (xlen - 1)) & 1;     // (ret.value >> 31) & 1
                    unsigned long csr  = ret.value & 0xFFF;                 // биты [11:0]
                    unsigned long width = ((ret.value >> 12) & 0x3F) + 1;   // биты [17:12] + 1

                    print_string("raw counter_info = ");
                    print_hex(ret.value);
                    print_string("\r\nType: ");
                    print_string(type ? "firmware" : "hardware");
                    print_string("\r\n");

                    if (!type) {
                        print_string("CSR number: ");
                        print_hex(csr);
                        print_string("\r\nWidth: ");
                        print_int(width);
                        print_string(" bits\r\n");
                    } else {
                        print_string("CSR/Width: N/A for firmware counters\r\n");
                    }

                    print_string("\r\n");
                } else {
                    print_string("Error: Invalid counter ID (code: ");
                    print_int(ret.error);
                    print_string(")\r\n");
                }
                break;

            case '4':
                print_string("System Shutdown...\r\n");
                sbi_call(SBI_EXT_SRST, SBI_EXT_SHUTDOWN, 0, 0, 0);
                break;

            default:
                print_string("Invalid choice. Please select 1-4.\r\n");
                break;
        }
    }
}

__attribute__((section(".text.boot")))
__attribute__((naked))
void boot(void) {
    __asm__ __volatile__(
        "mv sp, %[stack_top]\n"
        "j kernel_main\n"
        :
        : [stack_top] "r" (__stack_top)
    );
}
