#ifndef SUPERMARKET_BACKUP_DIALOG_H
#define SUPERMARKET_BACKUP_DIALOG_H

#include <windows.h>

#include "inventory.h"

#include <string>
#include <vector>

// Opens the backup and restore window. Returns true when a restore completed.
bool showBackupManagementDialog(HWND owner, HINSTANCE instance,
                                std::string& inventoryPath,
                                const std::string& historyPath,
                                const std::string& pathConfigPath,
                                const std::string& backupDirectory,
                                const AutoBackupStatus& autoBackupStatus,
                                ProductList& products,
                                std::vector<LossRequest>& requests,
                                std::vector<StockMovement>& movements);

#endif
