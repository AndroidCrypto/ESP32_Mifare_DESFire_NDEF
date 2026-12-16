// ==============================================================
// Print helpers

void printVersionInfo(const DF_VersionInfo& info) {
  if (!info.isValid) {
    Serial.println("Version Info: Invalid / Not loaded");
    return;
  }

  Serial.println("================ CARD VERSION INFO ================");
  Serial.printf("Generation       : MIFARE DESFire EV%d\n", info.swMajorVersion);
  Serial.printf("Total Storage    : %lu bytes (Raw SW: 0x%02X)\n", info.storageSizeBytes, info.swStorageSizeRaw);

  Serial.print("UID (7 bytes)    :");
  for (int i = 0; i < 7; i++) Serial.printf(" %02X", info.uid[i]);
  Serial.println();

  Serial.print("Batch Number     :");
  for (int i = 0; i < 5; i++) Serial.printf(" %02X", info.batchNumber[i]);
  Serial.println();

  Serial.printf("Production Date  : Week %02X / 20%02X\n", info.productionWeek, info.productionYear);
  Serial.printf("Hardware Info    : Vendor=0x%02X, Type=0x%02X.%02X, Ver=%d.%d, Proto=0x%02X\n",
                info.hwVendorID, info.hwType, info.hwSubType, info.hwMajorVersion, info.hwMinorVersion, info.hwProtocol);
  Serial.printf("Software Info    : Vendor=0x%02X, Type=0x%02X.%02X, Ver=%d.%d, Proto=0x%02X\n",
                info.swVendorID, info.swType, info.swSubType, info.swMajorVersion, info.swMinorVersion, info.swProtocol);
  Serial.println("===================================================");
}

void printKeySettings(const DF_KeySettings& ks) {
  if (!ks.isValid) {
    Serial.println("Key Settings: Invalid / Not loaded");
    return;
  }

  Serial.println("================== KEY SETTINGS ===================");
  Serial.printf("Raw Bytes        : Settings=0x%02X, MaxKeys=0x%02X\n", ks.rawSettingsByte, ks.rawMaxKeysByte);

  const char* keyTypeStr = "UNKNOWN";
  switch (ks.keyType) {
    case DF_KEY_DES_2K3DES: keyTypeStr = "DES / 2K3DES (Legacy 0x0A or ISO 0x1A)"; break;
    case DF_KEY_3K3DES: keyTypeStr = "3K3DES (ISO 0x1A)"; break;
    case DF_KEY_AES: keyTypeStr = "AES-128 (EV1 0xAA or EV2 0x71)"; break;
    default: break;
  }
  Serial.printf("Crypto Key Type  : %s\n", keyTypeStr);
  Serial.printf("Max No. of Keys  : %d\n", ks.maxKeys);
  Serial.printf("Master Key Change: %s\n", ks.allowMasterKeyChange ? "Allowed" : "FROZEN (Not changeable)");
  Serial.printf("Dir/File Listing : %s\n", ks.freeDirectoryList ? "FREE (No auth needed)" : "AUTH REQUIRED (Master/App key needed)");
  Serial.printf("Create/Delete    : %s\n", ks.freeCreateDelete ? "FREE (No auth needed)" : "AUTH REQUIRED (Master key needed)");
  Serial.printf("Settings Change  : %s\n", ks.allowConfigChange ? "Allowed" : "FROZEN (Configuration locked)");

  Serial.print("ChangeKey Rights : ");
  if (ks.changeKeyAccessRights == 0x0E) {
    Serial.println("0x0E (Key itself can change its own value)");
  } else if (ks.changeKeyAccessRights == 0x0F) {
    Serial.println("0x0F (All keys FROZEN / Not changeable)");
  } else {
    Serial.printf("0x%02X (Auth with Key #%d required to change keys)\n", ks.changeKeyAccessRights, ks.changeKeyAccessRights);
  }
  Serial.println("===================================================");
}

void printApplicationList(const DF_ApplicationList& list) {
  if (!list.isValid) {
    Serial.println("Application List: Invalid / Not loaded");
    return;
  }

  Serial.println("================ APPLICATION LIST =================");
  Serial.printf("Total Applications: %d\n", list.count);

  if (list.count == 0) {
    Serial.println("  (No user applications present on card)");
  } else {
    for (uint8_t i = 0; i < list.count; i++) {
      Serial.printf("  App #%02d : AID = 0x%06lX\n", i, list.appIDs[i]);
    }
  }
  Serial.println("===================================================");
}

void printAccessNibble(const char* label, byte nibble) {
  Serial.printf("  %-15s: ", label);
  if (nibble == 0x0E) {
    Serial.println("0xE (FREE - No authentication required)");
  } else if (nibble == 0x0F) {
    Serial.println("0xF (NEVER - Access denied)");
  } else {
    Serial.printf("0x%X (Auth with Key #%d required)\n", nibble, nibble);
  }
}

void printFileList(const DF_FileList& list) {
  if (!list.isValid) {
    Serial.println("File List: Invalid / Not loaded");
    return;
  }

  Serial.println("==================== FILE LIST ====================");
  Serial.printf("Total Files in App: %d\n", list.count);
  if (list.count == 0) {
    Serial.println("  (No files present in this application)");
  } else {
    for (uint8_t i = 0; i < list.count; i++) {
      Serial.printf("  File #%02d : File ID = 0x%02X (%d)\n", i, list.fileIDs[i], list.fileIDs[i]);
    }
  }
  Serial.println("===================================================");
}

void printFileSettings(const DF_FileSettings& fs) {
  if (!fs.isValid) {
    Serial.println("File Settings: Invalid / Not loaded");
    return;
  }

  Serial.println("================== FILE SETTINGS ==================");
  Serial.printf("File ID          : 0x%02X (%d)\n", fs.fileID, fs.fileID);

  const char* typeStr = "UNKNOWN";
  switch (fs.fileType) {
    case DF_FILE_STANDARD_DATA: typeStr = "Standard Data File (0x00)"; break;
    case DF_FILE_BACKUP_DATA: typeStr = "Backup Data File (0x01)"; break;
    case DF_FILE_VALUE: typeStr = "Value File (0x02)"; break;
    case DF_FILE_LINEAR_RECORD: typeStr = "Linear Record File (0x03)"; break;
    case DF_FILE_CYCLIC_RECORD: typeStr = "Cyclic Record File (0x04)"; break;
    default: break;
  }
  Serial.printf("File Type        : %s\n", typeStr);

  const char* commStr = "UNKNOWN";
  switch (fs.commMode) {
    case DF_COMM_PLAIN: commStr = "Plain (0x00)"; break;
    case DF_COMM_MAC: commStr = "MAC Protected (0x01)"; break;
    case DF_COMM_ENC: commStr = "Fully Encrypted / Secured (0x03)"; break;
  }
  Serial.printf("Comm Mode        : %s\n", commStr);

  Serial.printf("Access Rights    : 0x%04X\n", fs.rawAccessRights);
  printAccessNibble("Read", fs.readAccess);
  printAccessNibble("Write", fs.writeAccess);
  printAccessNibble("Read & Write", fs.readWriteAccess);
  printAccessNibble("Change Settings", fs.changeAccess);

  if (fs.fileType == DF_FILE_STANDARD_DATA || fs.fileType == DF_FILE_BACKUP_DATA) {
    Serial.printf("File Size        : %lu bytes\n", fs.fileSize);
  } else if (fs.fileType == DF_FILE_VALUE) {
    Serial.printf("Lower Limit      : %ld\n", fs.lowerLimit);
    Serial.printf("Upper Limit      : %ld\n", fs.upperLimit);
    Serial.printf("Limited Credit   : %ld (Enabled: %s)\n", fs.limitedCreditValue, fs.limitedCreditEnabled ? "Yes" : "No");
  } else if (fs.fileType == DF_FILE_LINEAR_RECORD || fs.fileType == DF_FILE_CYCLIC_RECORD) {
    Serial.printf("Record Size      : %lu bytes\n", fs.recordSize);
    Serial.printf("Max Records      : %lu\n", fs.maxRecords);
    Serial.printf("Current Records  : %lu\n", fs.currentRecords);
  }
  Serial.println("===================================================");
}

// Helper: Format access right nibble into short readable string (e.g., "FREE", "DENY", "Key0")
void formatAccessShort(byte nibble, char* buf) {
  if (nibble == 0x0E) {
    strcpy(buf, "FREE");
  } else if (nibble == 0x0F) {
    strcpy(buf, "DENY");
  } else {
    sprintf(buf, "Key%d", nibble);
  }
}

// Helper: Convert KeyType enum to short label
const char* getShortKeyType(DF_KeyType kt) {
  switch (kt) {
    case DF_KEY_DES_2K3DES: return "DES/2K3DES";
    case DF_KEY_3K3DES: return "3K3DES";
    case DF_KEY_AES: return "AES-128";
    default: return "UNKNOWN";
  }
}

// Helper: Convert CommMode enum to short label
const char* getShortCommMode(DF_CommMode cm) {
  switch (cm) {
    case DF_COMM_PLAIN: return "Plain";
    case DF_COMM_MAC: return "MAC";
    case DF_COMM_ENC: return "Secured";
    default: return "?";
  }
}

// Main Card Inventory Table Printer
void printCardInventoryTable(DESFire_AC& df) {
  Serial.println("\n================================================================================");
  Serial.println("                           MIFARE DESFIRE CARD INVENTORY                        ");
  Serial.println("================================================================================");

  // 1. Card & PICC Master Info
  df.resetSession();
  uint32_t freeMem = 0;
  bool hasMem = (df.plainGetFreeMemory(&freeMem) == DF_STATUS_OK);
  bool hasVer = (df.plainGetVersion() == DF_STATUS_OK);
  bool hasPiccKs = (df.plainGetKeySettings() == DF_STATUS_OK);

  if (hasVer) {
    Serial.printf("Card Type : DESFire EV%d | UID: %02X%02X%02X%02X%02X%02X%02X | Total: %lu B",
                  df.versionInfo.swMajorVersion,
                  df.versionInfo.uid[0], df.versionInfo.uid[1], df.versionInfo.uid[2],
                  df.versionInfo.uid[3], df.versionInfo.uid[4], df.versionInfo.uid[5],
                  df.versionInfo.uid[6], df.versionInfo.storageSizeBytes);
  } else {
    Serial.print("Card Type : Unknown");
  }

  if (hasMem) {
    Serial.printf(" | Free: %lu B\n", freeMem);
  } else {
    Serial.println();
  }

  if (hasPiccKs) {
    Serial.printf("PICC Root : Auth=%s | Keys=%d | AppList=%s | CreateApp=%s\n",
                  getShortKeyType(df.keySettings.keyType),
                  df.keySettings.maxKeys,
                  df.keySettings.freeDirectoryList ? "FREE" : "AUTH",
                  df.keySettings.freeCreateDelete ? "FREE" : "AUTH");
  }
  Serial.println("--------------------------------------------------------------------------------");

  // 2. Get All Applications
  if (df.plainGetApplicationIDs() != DF_STATUS_OK) {
    Serial.println("ERROR: Could not retrieve Application IDs (Authentication required?).");
    Serial.println("================================================================================\n");
    return;
  }

  if (df.appList.count == 0) {
    Serial.println("No Applications found on this card.");
    Serial.println("================================================================================\n");
    return;
  }

  // 3. Iterate through every Application
  for (uint8_t a = 0; a < df.appList.count; a++) {
    uint32_t aid = df.appList.appIDs[a];
    if (df.plainSelectApplication(aid) != DF_STATUS_OK) {
      Serial.printf("\n[App #%02d] AID: 0x%06lX -> ERROR selecting application!\n", a, aid);
      continue;
    }

    // App Header
    Serial.printf("\n[App #%02d] AID: 0x%06lX", a, aid);
    if (df.plainGetKeySettings() == DF_STATUS_OK) {
      Serial.printf(" | Auth: %-10s | MaxKeys: %2d | FileList: %-4s | CreateFile: %-4s\n",
                    getShortKeyType(df.keySettings.keyType),
                    df.keySettings.maxKeys,
                    df.keySettings.freeDirectoryList ? "FREE" : "AUTH",
                    df.keySettings.freeCreateDelete ? "FREE" : "AUTH");
    } else {
      Serial.println(" | KeySettings: Protected/Error");
    }

    // Get Files inside this Application
    DF_StatusCode fileStatus = df.plainGetFileIDs();
    if (fileStatus != DF_STATUS_OK) {
      Serial.printf("  -> File List locked or error (Status Code: %d)\n", fileStatus);
      continue;
    }

    if (df.fileList.count == 0) {
      Serial.println("  -> (No files in this application)");
      continue;
    }

    // Table Header for Files
    Serial.println("  +--------+---------------+---------+------------------+------+------+------+------+");
    Serial.println("  | FileID | Type          | Comm    | Size / Capacity  | Read | Wrte | R&W  | Chng |");
    Serial.println("  +--------+---------------+---------+------------------+------+------+------+------+");

    for (uint8_t f = 0; f < df.fileList.count; f++) {
      byte fid = df.fileList.fileIDs[f];
      if (df.plainGetFileSettings(fid) != DF_STATUS_OK) {
        Serial.printf("  |  0x%02X  | ERROR reading file settings                                       |\n", fid);
        continue;
      }

      const DF_FileSettings& fs = df.fileSettings;
      const char* typeName = "Unknown";
      char sizeStr[20] = "-";

      switch (fs.fileType) {
        case DF_FILE_STANDARD_DATA:
          typeName = "Standard Data";
          sprintf(sizeStr, "%lu B", fs.fileSize);
          break;
        case DF_FILE_BACKUP_DATA:
          typeName = "Backup Data";
          sprintf(sizeStr, "%lu B", fs.fileSize);
          break;
        case DF_FILE_VALUE:
          typeName = "Value File";
          sprintf(sizeStr, "[%ld..%ld]", fs.lowerLimit, fs.upperLimit);
          break;
        case DF_FILE_LINEAR_RECORD:
          typeName = "Linear Record";
          sprintf(sizeStr, "%lu/%lu x %luB", fs.currentRecords, fs.maxRecords, fs.recordSize);
          break;
        case DF_FILE_CYCLIC_RECORD:
          typeName = "Cyclic Record";
          sprintf(sizeStr, "%lu/%lu x %luB", fs.currentRecords, fs.maxRecords, fs.recordSize);
          break;
        case DF_FILE_TRANSACTION_MAC:
          typeName = "Transact. MAC";
          sprintf(sizeStr, "12 B (TMC+MAC)");
          break;
        default:
          break;
      }

      char rStr[6], wStr[6], rwStr[6], cStr[6];
      formatAccessShort(fs.readAccess, rStr);
      formatAccessShort(fs.writeAccess, wStr);
      formatAccessShort(fs.readWriteAccess, rwStr);
      formatAccessShort(fs.changeAccess, cStr);

      Serial.printf("  |  0x%02X  | %-13s | %-7s | %-16s | %-4s | %-4s | %-4s | %-4s |\n",
                    fid, typeName, getShortCommMode(fs.commMode), sizeStr, rStr, wStr, rwStr, cStr);
    }
    Serial.println("  +--------+---------------+---------+------------------+------+------+------+------+");
  }
  Serial.println("================================================================================\n");
}

void printKeySetVersions(DESFire_AC& df) {
  const size_t MAX_KEYSETS = 16;
  byte versions[MAX_KEYSETS];
  size_t count = 0;

  Serial.println("================ KEY SET VERSIONS =================");
  DF_StatusCode st = df.getKeySetVersions(versions, MAX_KEYSETS, &count);
  if (st != DF_STATUS_OK) {
    Serial.printf("Status           : Error reading KeySet versions (%s)\n", df.getStatusMessage(st));
    Serial.println("===================================================");
    return;
  }

  Serial.printf("Configured Sets  : %u\n", (unsigned int)count);
  for (size_t i = 0; i < count; i++) {
    byte ver = *(versions + i);
    if (i == 0) {
      Serial.printf("  Active KeySet  : Version 0x%02X (Currently active)\n", ver);
    } else {
      Serial.printf("  Other Set #%u   : Version 0x%02X (Inactive / Uninitialized)\n",
                    (unsigned int)i, ver);
    }
  }
  Serial.println("===================================================");
}

void printKeySettingsEx(const DF_KeySettingsEx& ksEx) {
  if (!ksEx.isValid) {
    Serial.println("Key Settings Ex: Invalid / Not loaded");
    return;
  }

  // First print all standard KeySettings fields using the existing helper
  printKeySettings(ksEx.base);

  // Then print the EV2/EV3 Multi-KeySet extension fields if present
  Serial.println("--------------- KEY SET EXTENSION -----------------");
  if (!ksEx.hasKeySets) {
    Serial.println("Multi-KeySets    : Disabled (Standard single-keyset App)");
  } else {
    Serial.println("Multi-KeySets    : ENABLED");
    Serial.printf("AKS Version      : 0x%02X\n", ksEx.aksVersion);
    Serial.printf("Max KeySets      : %u\n", ksEx.maxKeySets);
    Serial.printf("Max Key Size     : %u bytes (%u-bit)\n", ksEx.maxKeySize, ksEx.maxKeySize * 8);
    Serial.print("RollKey Rights   : ");
    if (ksEx.rollKeyAccessRights == 0x0E) {
      Serial.println("0x0E (Free / Any key)");
    } else if (ksEx.rollKeyAccessRights == 0x0F) {
      Serial.println("0x0F (FROZEN / Rolling disabled)");
    } else {
      Serial.printf("0x%02X (Auth with Key #%u required to roll KeySets)\n",
                    ksEx.rollKeyAccessRights, ksEx.rollKeyAccessRights);
    }
  }
  Serial.println("===================================================");
}

// End of Printer helpers
// ==============================================================
