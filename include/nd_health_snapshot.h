#ifndef ND_HEALTH_SNAPSHOT_H
#define ND_HEALTH_SNAPSHOT_H

#define ND_HEALTH_ROWS 64
struct NDHealthRow {
    char id[20];
    unsigned short online,stale;
    char value[32];
};

struct NDHealthSnapshot {
    unsigned short count;
    struct NDHealthRow rows[ND_HEALTH_ROWS];
};

#endif
