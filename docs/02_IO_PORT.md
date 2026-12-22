## Step 2: Output characters through I/O Ports

Goal: Use x86 port I/O to output characters from guest to the host terminal. We use exit handler loop, basic structure of every VMM.

x86 has seperate 16 bit I/O address space (ports 0x0000 — 0xFFFF) which are accessed through in and out instructions. In this particular step, every i/o port instruction causes `KVM_RUN` to return with `KVM_EXIT_IO`.

```
out 0x10, al    -> Write AL to port 0x10 -> KVM_EXIT_IO (DIRECTION=OUT)
in al, 0x10     -> Read port 0x10 into AL -> KVM_EXIT_IO (DIRECTION=IN)
```

Exit handler loop
A VMM runs KVM_RUN in a loop rather than calling it just once:

```cpp
for (;;) {
    ioctl(vcpufd, KVM_RUN, NULL);
    switch (run->exit_reason) {
        case KVM_EXIT_IO:   /* Handle I/O */  break;
        case KVM_EXIT_HLT:  /* Stop */        goto done;
    }
}
```

Initially in step 1, we called `KVM_RUN` once after which it exited using  `KVM_HLT`, here we call it again after every I/O operation to continue guest execution until the loop receives a  `KVM_EXIT_HLT` instruction.

### Implementation
Updating the guest code and execution loop in `microkvm.cpp`, and add character output port `PIO_PORT` (0x10) to microkvm. 

#### Guest Code
```cpp
static const unsigned char guest_code[] = {
    0xB0, 'H',     /* mov al, 'H' */
    0xE6, 0x10,    /* out 0x10, al */
    0xB0, 'i',     /* mov al, 'i' */
    0xE6, 0x10,    /* out 0x10, al */
    0xB0, '\n',    /* mov al, '\n' */
    0xE6, 0x10,    /* out 0x10, al */
    0xf4           /* hlt */
};
```

- `0xB0` = `mov al, imm8` (load an immediate byte into AL)
- `0xE6` = `out imm8, al` (write AL to specified port)
- AL is low 8-bit of RAX (64-bit accumulator general-purpose register, commonly used to hold function return values & perform arithmetic or scratch operations.)

#### Exit Handler Loop
```cpp
for (;;) {
    ioctl(vcpufd, KVM_RUN, NULL);

    switch (run->exit_reason) {
    case KVM_EXIT_IO:
        if (run->io.port == PIO_PORT && run->io.direction == KVM_EXIT_IO_OUT) {
            putchar(*(char *)((char *)run + run->io.data_offset));
        }
        break;
    case KVM_EXIT_HLT:
        printf("Guest halted.\n");
        goto done;
    }
}
```

#### Results
```
Hi
Guest halted.
```
`Hi` and the newlines comes from the guest's three out instructions, rendered by the VMM.
`Guest halted` is printed by the VMM after receiving `KVM_EXIT_HLT` 

Here Port I/O in this step is required only for checking the port number and output direction, then printing one character. Port number and data is passed to VMM by KVM through `KVM_EXIT_IO` and shared memory.

So during `out` instruction
```
Guest execution
  ↓
VM exit
  ↓
Userspace device emulation (putchar)
  ↓
VM entry (KVM_RUN)
```
this is the loop flow.
