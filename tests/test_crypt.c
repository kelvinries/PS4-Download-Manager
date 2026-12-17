#include "crypt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void hex(const char *l, const uint8_t *p, size_t n){ printf("%s ", l); for(size_t i=0;i<n;i++) printf("%02x",p[i]); printf("\n"); }
int main(void){
    uint8_t o[64]; sha1_t a; sha256_t b;
    sha1_init(&a); sha1_update(&a,"abc",3); sha1_final(&a,o); hex("sha1",o,20);
    sha256_init(&b); sha256_update(&b,"abc",3); sha256_final(&b,o); hex("sha256",o,32);
    uint8_t big[1000]; for(int i=0;i<1000;i++) big[i]=(uint8_t)i;
    sha256_init(&b); sha256_update(&b,big,333); sha256_update(&b,big+333,667); sha256_final(&b,o); hex("sha256big",o,32);
    hmac_sha256((const uint8_t*)"key",3,(const uint8_t*)"The quick brown fox",19,o); hex("hmac",o,32);
    pbkdf2_sha256((const uint8_t*)"password",8,(const uint8_t*)"salt",4,1000,o,40); hex("pbkdf2",o,40);
    uint8_t v0[32],v1[32],v2[32];
    pbkdf2_sha256_multi((const uint8_t*)"password",8,(const uint8_t*)"salt",4,10,3,2,v0,v1,v2); hex("m0",v0,32); hex("m1",v1,32); hex("m2",v2,32);
    printf("crc32 %08x\n", crc32_update(0,big,1000)); printf("crc64 %016llx\n",(unsigned long long)crc64_update(0,big,1000));
    if (getenv("AESKEY")) { uint8_t key[32], iv[16]; static uint8_t d[4096]; FILE *f=fopen("/tmp/aes_in.bin","rb"); fread(key,1,32,f); fread(iv,1,16,f); fclose(f);
      int bits=atoi(getenv("AESBITS")); f=fopen(getenv("AESKEY"),"rb"); size_t n=fread(d,1,sizeof d,f); fclose(f);
      aes_t s; aes_init_dec(&s,key,bits); aes_cbc_decrypt(&s,iv,d,d,n); fwrite(d,1,n,stdout); }
    return 0;}
