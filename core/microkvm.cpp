#include "microkvm.h"
#include <asm/kvm.h>
#include <cstdint>
#include <cstdio>
#include <fcntl.h>
#include <ios>
#include <sys/types.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <linux/kvm.h>
#include <sys/mman.h>
#include <stdexcept>
#include <stddef.h>
#include <cstring>
#include <cstdlib>
#include <iostream>
#include <fstream>
#include <vector>

class KvmDevice {
    private:
        int kvmfd = -1;
        int vmfd = -1;
        int vcpufd = -1;
        int mmap_size = -1;
        void* guest_mem = MAP_FAILED;
        size_t guest_mem_size = 64 * 1024 * 1024;
        struct kvm_run* run = nullptr;
        kvm_sregs sregs{};
        kvm_regs regs{};
        static void check(int ret, const char* msg) {
            if (ret < 0) {
                std::perror(msg);
                throw std::runtime_error(msg);
            }
        }
        static constexpr uint16_t PIO_PORT = 0x10;
        void load_guest_binary(const char* path){
            std::ifstream file(
                path,
                std::ios::binary | std::ios::ate
            );
            if (!file){
                throw std::runtime_error("Failed to open guest bin");
            }
            std::streamoff size = 
                static_cast<std::streamoff>(file.tellg());
            if (size < 0 ||
                static_cast<std::uint64_t>(size) > guest_mem_size){
                    throw std::runtime_error("Invalid guest binary size");
            }
            file.seekg(0, std::ios::beg);

            if(!file.read(
                static_cast<char*>(guest_mem),
                static_cast<std::streamsize>(size)
            )) {
                throw std::runtime_error("Failed to read guest binary");
            }
            std::cout << "Loaded guest: " << size << " bytes\n";
        }
        std::uint8_t device_counter = 0;
        
    public:
        KvmDevice(){
            // 1. Open /dev/kvm and create a VM
            // `/dev/kvm` is the Linux character device file that acts as 
            // the bridge between user-space programs Linux kernel's 
            // built-in hypervisor
            kvmfd = open("/dev/kvm", O_RDWR | O_CLOEXEC);

            if (kvmfd < 0) {
                std::perror("Failed to open /dev/kvm");
                throw std::runtime_error("Failed to open /dev/kvm");
            }

            // Creates a VM; an empty container with no CPUs or memory yet.
            vmfd = ioctl(kvmfd, KVM_CREATE_VM, 0);
            if (vmfd < 0) {
                std::perror("KVM_CREATE_VM error");
                return;
            }
            
            // 2. Allocating and registering guest memory
            
            guest_mem = mmap(
                nullptr,                        // Let the OS choose the address
                guest_mem_size,                      // Size of guest memory
                PROT_READ | PROT_WRITE,         // Guest RAM's read and write permissions
                MAP_PRIVATE | MAP_ANONYMOUS,    // Private memory (not backed by a file)
                -1,                             // File descriptor = -1, for ANONYMOUS
                0                               // Offset set to 0
            );

            if (guest_mem == MAP_FAILED){
                std::perror("mmap");
                return;
            }

            // This tells KVM to associate guest physical address 0 with this host virtual address. 
            // The memory slot identifies the backing store for guest physical memory and is used 
            // to set up second-stage address translation, such as EPT/NPT.


            /* Slot 0: GPA 0x00000 – 0xCFFFF (832 KB) */
            kvm_userspace_memory_region region1{};

            region1.slot = GuestMemory::SLOT0_ID;
            region1.guest_phys_addr = GuestMemory::SLOT0_GPA;
            region1.memory_size = GuestMemory::SLOT0_SIZE;
            region1.userspace_addr = 
                    reinterpret_cast<uintptr_t>(guest_mem) + GuestMemory::SLOT0_GPA;

            /* Slot 1: GPA 0xD1000 - 0xFFFFF (188 KB) */
            kvm_userspace_memory_region region2{};

            region2.slot = GuestMemory::SLOT1_ID;
            region2.guest_phys_addr = GuestMemory::SLOT1_GPA;
            region2.memory_size = GuestMemory::SLOT1_SIZE;
            region2.userspace_addr = 
                reinterpret_cast<uintptr_t>(guest_mem) + GuestMemory::SLOT1_GPA;

            /* Register each slot */
            check(ioctl(vmfd, KVM_SET_USER_MEMORY_REGION, &region1), "KVM_SET_USER_MEMORY_REGION");
            check(ioctl(vmfd, KVM_SET_USER_MEMORY_REGION, &region2), "KVM_SET_USER_MEMORY_REGION");

            /* GPA 0xD0000 — 0xD0FFF: no registered slot -> MMIO */
            
            auto* pml4 = reinterpret_cast<uint64_t*>(
                static_cast<char*>(guest_mem) + 0x70000
            );

            auto* pdpt = reinterpret_cast<uint64_t*>(
                static_cast<char*>(guest_mem) + 0x71000
            );

            auto* pd = reinterpret_cast<uint64_t*>(
                static_cast<char*>(guest_mem) + 0x72000
            );

            // Clear the three 4 KB tables
            std::memset(pml4, 0, 4096);
            std::memset(pdpt, 0, 4096);
            std::memset(pd, 0, 4096);

            // Connect the page table hierarchy
            pml4[0] = 0x71000 | 0x3;
            pdpt[0] = 0x72000 | 0x3;
            pd[0] = 0x00000 | 0x83;

            // 4. Create vCPU and map kvm_run
            load_guest_binary("core/guest.bin");
            
            vcpufd = ioctl(vmfd, KVM_CREATE_VCPU, 0);
            check(vcpufd, "KVM_CREATE_VCPU");

            /* Configure guest CPUID */
            constexpr uint32_t MAX_CPUID_ENTRIES = 256;

            std::vector<uint8_t> cpuid_buffer(
                sizeof(kvm_cpuid2) +
                MAX_CPUID_ENTRIES * sizeof(kvm_cpuid_entry2)
            );

            auto* cpuid = reinterpret_cast<kvm_cpuid2*>(
                cpuid_buffer.data()
            );

            cpuid->nent = MAX_CPUID_ENTRIES;

            // Get features supported by the host/KVM
            check(
                ioctl(kvmfd, KVM_GET_SUPPORTED_CPUID, cpuid),
                "KVM_GET_SUPPORTED_CPUID"
            );
            
            // Expose those features to the guest
            check(
                ioctl(vcpufd, KVM_SET_CPUID2, cpuid),
                "KVM_SET_CPUID2"
            );
            
            mmap_size = ioctl(kvmfd, KVM_GET_VCPU_MMAP_SIZE, 0);
            check(mmap_size, "KVM_GET_VCPU_MMAP_SIZE");
            run =  static_cast<struct kvm_run*>(
                mmap(nullptr, mmap_size, PROT_READ | PROT_WRITE, MAP_SHARED, vcpufd, 0)
            );


            // 5. Initialize Registers
            check(ioctl(vcpufd, KVM_GET_SREGS, &sregs), "KVM_GET_SREGS");       // KVM_GET_SREGS: ioctl commands that reads special register from vCPU(vcpufd). used to initialize guest CPU's execution mode, memory segmentation and paging state
            // Configuring guest CPU's code segment (cs) so instructions fetching starts from physical memory address 0x0 and not the default x86
            sregs.cs.base = 0;
            sregs.cs.selector = 0;
            // Setting the KVM registers with configured code segment values (cs)
            sregs.efer |= (1<<8);    /* LME = Long Mode Enable*/
            check(ioctl(vcpufd, KVM_SET_SREGS, &sregs), "KVM_SET_SREGS");
            /* General Registers - Start from zero */

            // Clears the entire regs struct (which is of type struct kvm_regs) 
            // by setting all its bytes to 0. This ensures no garbage values from 
            // uninitialized memory are accidentally loaded into general-purpose registers like rax, rbx, or rsp.
            std::memset(&regs, 0, sizeof(regs));
            // sets intruction pointer (rip) to 0, tells vCPU to start code execution beginning from memory address 0x0
            regs.rip = 0;
            // sets cpu flags register  to 2 (0b10 binary)
            regs.rflags = 0x2;      /* bit 1 is reserved and must be set */
            // sends modified register values to the kvm kernel driver to apply
            check(ioctl(vcpufd, KVM_SET_REGS, &regs), "KVM_SET_REGS");


            // 6. Run & Check exit reason
            bool running = true;
            while(running) {
                check(ioctl(vcpufd, KVM_RUN, 0), "KVM_RUN");
                switch (run->exit_reason) {
                    case KVM_EXIT_MMIO:
                        if(run->mmio.phys_addr == GuestMemory::MMIO_START){
                            if (run->mmio.is_write){
                                char c = run->mmio.data[0];
                                device_counter++;
                                if (c != '\n')
                                    std::cout << "[MMIO write @ 0x" << std::hex << run->mmio.phys_addr << std::dec << "] " << static_cast<char>(c) << '\n';
                            } else {
                                run->mmio.data[0] = device_counter;
                                std::cout << "[MMIO read @ 0x" << std::hex << run->mmio.phys_addr << std::dec << "] " << static_cast<unsigned>(device_counter) << '\n';
                            }
                        }
                        break;
                    case KVM_EXIT_IO:
                        if(run->io.port == PIO_PORT && run->io.direction == KVM_EXIT_IO_OUT){
                            putchar(*(char *) ((char *)run + run->io.data_offset));
                        }
                        break;
                    case KVM_EXIT_HLT:
                        std::cout << "Guest halted. \n";
                        running = false;
                        break;
                    case KVM_EXIT_SHUTDOWN:
                        std::cerr << "Guest triple-faulted (KVM_EXIT_SHUTDOWN).\n";
                        running = false;
                        break;
                    default:
                        std::printf("Unexpected exit reason: %u\n", run->exit_reason);
                        running = false;
                        break;
                }
            }
        }
        ~KvmDevice() {
            if (run != MAP_FAILED) munmap(run, mmap_size);
            if (guest_mem != MAP_FAILED) munmap(guest_mem, guest_mem_size);
            if (vcpufd >= 0) close(vcpufd);
            if (vmfd >= 0) close(vmfd);
            if (kvmfd >= 0) close(kvmfd);
        }
};

int main() {
    KvmDevice dev;
    return 0;
}