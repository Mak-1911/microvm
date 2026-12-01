### Phase A: CPU Virtualization
The idea started from using a physical processor's hardware to let a virtual machine (VM) run a guest code directly on the physical CPU at near-native speeds. Subpart of bigger goal to build a sandbox from scratch for agent utilization. In this phase we cover:  
- Creating a VM  
- Running guest code on real CPU via KVM
- Handling transactions between guest and code.

## Step 1:
`Run a single guest instruction (hlt) on a real CPU using KVM API. No I/O modes, just a basic demonstration that guest code executes natively through hardware virtualization`

#### KVM API Hierarchy
KVM API is set of system ioctl command calls on file descriptors in three levels:
```
/dev/kvm  (system fd)
  └── VM fd        (ioctl KVM_CREATE_VM)
        └── vCPU fd  (ioctl KVM_CREATE_VCPU)
```
Each level controls a different scope:
- **System File Descriptor or System FD**: Allows to query capabilities and access global parameters
- **VM fd or Virtual Machine File Descriptor** manages memory regions and to create vCPUs
- **vCPU fd** lets the system set special and general registers, running guest code and reading exit info.

#### The HLT 
`hlt` (opcode 0xF4) halts the CPU until the next interrupt. For the basic guest code, when we execute hlt, it causes kvm_run to return with  kvm_exit_hlt (value 5). The hypervisor decides how to respond. In this case it prints a success message and exits.

`NOTE: a hypervisor is a software layer that lets you run multiple seperate operating systems on one physical computer at the same time.`


The workflow we follow is.
	Open /dev/kvm (Linux character file that serves as the API for Kernel based VM — KVM) —> system command to kernel (ioctl) to create vm (KVM_CREATE_VM) —> dynamic memory allocation (allocating large blocks of zero-initialized RAM directly from OS standard) —> system command to kernel to set user memory region & register memory —> copy instruction into guest physical address which is backed by the host userspace memory buffer —> KVM_CREATE_VCPU —> mmap(vcpufd) → kvm_run  —> KVM set special registers  —> KVM set general registers —> KVM_RUN

Once KVM_RUN is executed, the code enters guest then begins execution and then hlt at GPA 0 after which VM exits. Record the exit reason and return from KVM_RUN.

Revisit: 
dynamic memory allocation
mmap(vCPUfd)
KVM_SET_USER_MEMORY_REGION 

![[Pasted image 20261120004004.png]]


