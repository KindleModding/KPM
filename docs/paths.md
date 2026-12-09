# Paths
KPM stores its package database in
- `/mnt/us/kpm/kpm.db` - This file stores internal KPM data
- `/mnt/us/kpm/config/` - This folder contains configuration data for KPM packages
- `/mnt/us/kpm/data/` - This folder contains persistent data for KPM packages
- `/mnt/us/kpm/packages/` - This folder contains KPM packages
- `/mnt/us/kpm/tmp/` - This folder is used to store temporary files such as package downloads
- `/mnt/us/kpm/cache/` - This folder is used to store cached data (such as screenshots)

Older versions of KPM used `/mnt/us/kmc/kpm` instead of `/mnt/us/kpm`.  
This folder is migrated by the KPM package's own `install.sh` script.