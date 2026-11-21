### Phase A: CPU Virtualization
The idea started from using a physical proceessor's hardware to let a virtual machine (VM) run a guest code directly on the physical CPU at near-native speeds. Subpart of bigger goal to build a sandbox from scratch for agent utilization. In this phase we cover:  
- Creating a VM  
- Running guest code on real CPU via KVM
- Handling transactions between guest and code.

#### Part 1:
