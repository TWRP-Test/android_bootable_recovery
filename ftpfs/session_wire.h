#ifndef FTPFS_SESSION_WIRE_H
#define FTPFS_SESSION_WIRE_H
/* Internal v1 wire: explicit LE bytes, one SOCK_SEQPACKET record per message.
 * Keep the daemon and Recovery copies byte-identical. No credentials or paths. */
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
enum { FTPFS_HELLO=1, FTPFS_ATTACH=2, FTPFS_RUNNING=3, FTPFS_STOP=4, FTPFS_ERROR=5 };
static inline int ftpfs_wire_send(int socket_fd, unsigned type, int attached, uint32_t code) {
  unsigned char bytes[16]={'F','T','P','1',1,0,0,0,16,0,0,0,0,0,0,0};
  bytes[6]=(unsigned char)type;
  for (unsigned i=0;i<4;++i) bytes[12+i]=(unsigned char)(code>>(8*i));
  struct iovec io={bytes,sizeof(bytes)};
  union { struct cmsghdr align; unsigned char bytes[CMSG_SPACE(sizeof(int))]; } control;
  struct msghdr msg;
  memset(&msg,0,sizeof(msg)); memset(&control,0,sizeof(control));
  msg.msg_iov=&io; msg.msg_iovlen=1;
  if (attached>=0) {
    msg.msg_control=control.bytes; msg.msg_controllen=sizeof(control.bytes);
    struct cmsghdr *c=CMSG_FIRSTHDR(&msg);
    c->cmsg_level=SOL_SOCKET; c->cmsg_type=SCM_RIGHTS; c->cmsg_len=CMSG_LEN(sizeof(int));
    memcpy(CMSG_DATA(c),&attached,sizeof(attached));
  }
  ssize_t n;
  do { n=sendmsg(socket_fd,&msg,MSG_NOSIGNAL); } while(n<0 && errno==EINTR);
  return n==(ssize_t)sizeof(bytes) ? 0 : -1;
}
static inline int ftpfs_wire_recv(int socket_fd, unsigned expected, int needs_fd, int *received) {
  unsigned char bytes[16];
  union { struct cmsghdr align; unsigned char bytes[CMSG_SPACE(64*sizeof(int))]; } control;
  struct iovec io={bytes,sizeof(bytes)};
  struct msghdr msg; memset(&msg,0,sizeof(msg)); memset(&control,0,sizeof(control));
  msg.msg_iov=&io; msg.msg_iovlen=1; msg.msg_control=control.bytes; msg.msg_controllen=sizeof(control.bytes);
  ssize_t n;
  do { n=recvmsg(socket_fd,&msg,MSG_CMSG_CLOEXEC); } while(n<0 && errno==EINTR);
  int fd=-1, count=0, invalid=0;
  if (received) *received=-1;
  if (n<0) return -1;
  for (struct cmsghdr *c=CMSG_FIRSTHDR(&msg); c; c=CMSG_NXTHDR(&msg,c)) {
    if (c->cmsg_level!=SOL_SOCKET || c->cmsg_type!=SCM_RIGHTS || c->cmsg_len<CMSG_LEN(0)) { invalid=1; continue; }
    size_t size=c->cmsg_len-CMSG_LEN(0);
    if (size%sizeof(int)) invalid=1;
    for (size_t i=0;i+sizeof(int)<=size;i+=sizeof(int)) {
      int value; memcpy(&value,(unsigned char*)CMSG_DATA(c)+i,sizeof(value));
      if (count++==0) fd=value; else close(value);
    }
  }
  static const unsigned char prefix[6]={'F','T','P','1',1,0};
  if (n!=16 || (msg.msg_flags&(MSG_TRUNC|MSG_CTRUNC)) || invalid || count!=needs_fd ||
      memcmp(bytes,prefix,6) || bytes[6]!=expected || bytes[7] || bytes[8]!=16 ||
      bytes[9] || bytes[10] || bytes[11] || bytes[12] || bytes[13] || bytes[14] || bytes[15]) {
    if (fd>=0) close(fd);
    errno=EPROTO; return -1;
  }
  if (received) *received=fd; else if(fd>=0) close(fd);
  return 0;
}
#endif
