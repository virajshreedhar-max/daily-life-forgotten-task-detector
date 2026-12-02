#ifndef SEED_H
#define SEED_H

#include "storage.h"

/* Replaces all task/history records with a realistic demonstration dataset.
 * All dates are generated relative to today so the demo always looks current. */
int seed_demo_data(App *app);

#endif /* SEED_H */
