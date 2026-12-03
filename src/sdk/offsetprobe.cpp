#include <cstdint>
#include <stdint.h>
#include <stddef.h>
#define __attribute__(x)
#include "il2cpp_core.h"
#include <cstdio>
#include <cstddef>
#define PC(x) printf("Class." #x " = 0x%zX\n",(size_t)offsetof(Il2CppClass,x))
#define PI(x) printf("Image." #x " = 0x%zX\n",(size_t)offsetof(Il2CppImage,x))
#define PA(x) printf("Assembly." #x " = 0x%zX\n",(size_t)offsetof(Il2CppAssembly,x))
#define PD(x) printf("Domain." #x " = 0x%zX\n",(size_t)offsetof(Il2CppDomain,x))
int main(){
    printf("sizeof Il2CppClass  = 0x%zX\n",sizeof(Il2CppClass));
    printf("sizeof Il2CppImage  = 0x%zX\n",sizeof(Il2CppImage));
    printf("sizeof Il2CppDomain = 0x%zX\n",sizeof(Il2CppDomain));
    printf("sizeof Il2CppAssembly=0x%zX\n",sizeof(Il2CppAssembly));
    printf("sizeof Il2CppType   = 0x%zX\n",sizeof(Il2CppType));
    printf("sizeof Il2CppGenericClass=0x%zX\n",sizeof(Il2CppGenericClass));
    PC(image); PC(name); PC(namespaze); PC(fields); PC(static_fields);
    PC(instance_size); PC(typeMetadataHandle); PC(flags); PC(token);
    PI(name); PI(nameNoExt); PI(assembly); PI(typeCount); PI(nameToClassHashTable); PI(codeGenModule);
    PA(image);
    PD(friendly_name); PD(domain_id);
    return 0;
}
