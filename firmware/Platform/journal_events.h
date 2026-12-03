#ifndef BALANCE_JOURNAL_EVENTS_H
#define BALANCE_JOURNAL_EVENTS_H
#include "history.h"

#if defined(BALANCE_RTOS) || defined(BALANCE_HOST_JOURNAL)
#define BALANCE_JOURNAL_EVENTS 1
#endif

typedef enum {
    JOURNAL_SUBMIT, JOURNAL_NOR, JOURNAL_STATS, JOURNAL_CUT, JOURNAL_RECOVER
} JournalOperation;

typedef struct {
    JournalOperation operation;
    GameResult result;
    unsigned phase;
} JournalRequest;

typedef enum {
    JOURNAL_COMMITTED, JOURNAL_FAILED, JOURNAL_RECOVERED, JOURNAL_RECOVERY_FAILED
} JournalResultKind;

typedef struct {
    JournalResultKind kind;
    uint32_t last_number, rejected;
    /* Borrowed by Game until it handles the reply. Game cannot request another
     * recovery before then, so Journal cannot rewrite the snapshot. */
    const ScoreHistory *history;
} JournalResult;

bool journal_post_request(const JournalRequest *request);
void journal_post_result(const JournalResult *result);
void runtime_journal_request(const JournalRequest *request);
void runtime_journal_tick(void);
void runtime_journal_result(const JournalResult *result);
#endif
