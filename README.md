# ParaCrypt (File Encryptor & Decryptor)

A modern, high-performance local directory and file encryption tool written in C++17. ParaCrypt walks target directories, partitions files into fixed-size chunks, processes them concurrently using a custom thread pool, and secures data chunk-by-chunk using authenticated **AES-256-GCM** with **PBKDF2-HMAC-SHA256** key derivation via OpenSSL 3.

---

## Project Overview

**ParaCrypt** is a local vault command-line interface (CLI) designed to safely transform plaintext directories into encrypted vaults and back again. It provides a clean, dependency-light C++ reference implementation demonstrating:

- **Authenticated Cryptography**: Uses OpenSSL 3's EVP API for **AES-256-GCM** encryption. Every chunk receives a unique random 16-byte salt and 12-byte nonce. Encryption keys (32 bytes) are derived dynamically in memory per chunk via **PBKDF2-HMAC-SHA256** (100,000 iterations). Fixed chunk headers are authenticated as Additional Authenticated Data (AAD) to prevent structural tampering.
- **Crash-Safe Atomic Storage**: Files are never overwritten in-place during encryption or decryption. All output is streamed sequentially into temporary staging files (`<filename>.sdfv.tmp`). Only when every single chunk across all target files succeeds does the storage adapter perform an atomic filesystem `rename()` over the original files. If any error or authentication failure occurs, temporary files are cleanly discarded and original files remain untouched.
- **Concurrent Job Execution**: Built around a decoupled architecture where directory scanners (`FileChunker`) produce domain manifests (`VaultManifest`), which are enqueued into a task dispatcher (`JobQueue`) and processed in parallel across an in-house worker `ThreadPool`. Chunks belonging to the same file are processed sequentially to guarantee file append order, while separate files process concurrently across available CPU cores.

### Who It's For
- **Developers & Systems Engineers** seeking a production-grade example of clean C++17 architecture separated by abstract interfaces (`EncryptionEngine`, `StorageAdapter`, `MetadataStore`).
- **Security Enthusiasts** looking for an educational reference on how chunked authenticated encryption and crash-safe filesystem operations should be structured without relying on heavyweight framework dependencies.

---

## Installation

These step-by-step setup instructions assume macOS or Linux. The project requires no package managers outside of Homebrew (on macOS) or standard system package managers (on Linux).

### Prerequisites

1. **C++17 Compiler & Build Tools**:
   - On macOS, install Xcode Command Line Tools (provides `clang++` and `make`):
     ```bash
     xcode-select --install
     ```
   - On Linux (Ubuntu/Debian):
     ```bash
     sudo apt update && sudo apt install build-essential
     ```

2. **OpenSSL 3** (The sole external development library):
   - On macOS via [Homebrew](https://brew.sh/):
     ```bash
     brew install openssl@3
     ```
   - On Linux (Ubuntu/Debian):
     ```bash
     sudo apt install libssl-dev
     ```

### Build Instructions

1. **Clone the Repository and Navigate to the Directory**:
   ```bash
   git clone <repository-url>
   cd ParaCrypt
   ```

2. **Compile the Executables**:
   ```bash
   make
   ```
   This compiles two executables in the root directory:
   - `encrypt_decrypt`: The primary command-line tool for directory and file encryption/decryption.
   - `cryption`: A legacy single-file utility wrapper built on the same cryptographic engine.

   > [!NOTE]
   > **Apple Silicon vs. Intel Macs / Custom OpenSSL Paths**:  
   > By default, the `Makefile` looks for OpenSSL 3 at `/opt/homebrew/opt/openssl@3` (Apple Silicon default). If you are building on an Intel Mac (`/usr/local/opt/openssl@3`) or custom Linux installation, specify `OPENSSL_PREFIX`:
   > ```bash
   > make OPENSSL_PREFIX=/usr/local/opt/openssl@3
   > ```

### Running the Test Suite

Verify your installation and build integrity by running the automated test suite:

```bash
make test
```

This runs:
1. `architecture_tests`: Unit assertions validating action parsing, AES-256-GCM encryption round-trips, binary header serialization/deserialization, chunk boundaries, and cryptographic tamper detection.
2. `test/run_roundtrip.sh`: An end-to-end integration test validating CLI execution, environment variable handling, and failure resilience against invalid actions or missing credentials.

---

## Environment Variables & Configuration

ParaCrypt does not read passwords from command-line arguments (preventing exposure in shell command histories or `ps` process lists). Instead, credentials are read at runtime from a local `.env` file in the current working directory.

Create a `.env` file containing your encryption password:

```bash
echo "VAULT_PASSWORD=your_secure_password_here" > .env
```

> [!TIP]
> **Supported Variables**: The credential loader (`ReadEnv`) recognizes `VAULT_PASSWORD`, `PASSWORD`, or `KEY`. If no key-value format is detected, it will also treat the first non-empty, non-comment line as the raw password text.
> 
> **Placement Strategy**: Always place your `.env` file **outside** the directory you intend to encrypt. While the scanner explicitly skips files literally named `.env` inside target directories, keeping your credentials separate avoids accidental packaging.

---

## Project Structure

The codebase is organized into modular subsystems communicating exclusively through abstract interfaces:

```
ParaCrypt/
├── main.cpp                              # Primary entry point; delegates execution to CliApplication
├── Makefile                              # Build rules for executables and test suites
├── .env                                  # Runtime password configuration file
├── src/app/
│   ├── cli/                              # CLI argument parsing and interactive terminal prompts
│   │   ├── CliApplication.hpp/.cpp       # Top-level orchestration and pipeline setup
│   ├── core/                             # Core domain primitives and enumerations
│   │   └── Action.hpp                    # Action enum (Encrypt, Decrypt) and string parsing helpers
│   ├── chunker/                          # Filesystem scanning and data partitioning
│   │   ├── FileChunker.hpp/.cpp          # Recursive directory walker and chunk boundary resolver (1 MB default)
│   ├── crypto/                           # Cryptographic implementation boundary (OpenSSL integration)
│   │   ├── EncryptionEngine.hpp          # Abstract cryptographic engine interface
│   │   ├── Aes256GcmEncryptionEngine.hpp/.cpp # AES-256-GCM + PBKDF2-HMAC-SHA256 implementation
│   │   └── EncryptedChunkFormat.hpp/.cpp # Binary packet header (SDFV magic bytes) serialization & parsing
│   ├── manifest/                         # Declarative data models for batch processing
│   │   ├── Manifest.hpp/.cpp             # ChunkManifest, FileManifest, and VaultManifest structures
│   ├── metadata/                         # Metadata persistence interface boundary
│   │   ├── MetadataStore.hpp             # Abstract metadata storage interface
│   │   ├── InMemoryMetadataStore.hpp/.cpp # In-memory validation store before disk commit
│   ├── storage/                          # Staged, atomic filesystem I/O adapter
│   │   ├── StorageAdapter.hpp            # Abstract disk I/O interface
│   │   ├── LocalFileStorageAdapter.hpp/.cpp # Staged chunk writes (.sdfv.tmp) and atomic filesystem renames
│   ├── jobs/                             # Concurrency scheduling and worker management
│   │   ├── JobQueue.hpp/.cpp             # Groups chunk jobs by file ID and schedules thread dispatch
│   │   └── ThreadPool.hpp/.cpp           # Fixed-size mutex/condition_variable worker pool
│   ├── fileHandling/                     # Environment configuration loaders
│   │   └── ReadEnv.hpp/.cpp              # Parses local .env file for credentials
│   └── encryptDecrypt/                   # Legacy single-file compatibility interface
│       ├── Cryption.hpp/.cpp             # Parses comma-separated task strings (<path>,<action>)
│       └── CryptionMain.cpp              # Standalone entry point for legacy `cryption` executable
└── test/                                 # Verification suite
    ├── architecture_tests.cpp            # C++ unit tests for core algorithms and format invariants
    └── run_roundtrip.sh                  # Bash integration script verifying CLI behavior
```

---

## Encryption Flow

Data transformation follows a rigorous, decoupled pipeline designed for memory efficiency, concurrent execution, and data integrity.

### 1. Directory Scanning & Chunk Partitioning (`FileChunker`)
When encryption is initiated (`./encrypt_decrypt <dir> encrypt`), `FileChunker` recursively iterates through the target directory. It ignores any `.env` file and divides regular files into sequential fixed-size chunks (defaulting to **1 MB** (`1048576` bytes)). Each chunk's byte offset and size are registered in an in-memory `VaultManifest`.

### 2. Credential Loading (`ReadEnv`)
Before any file modifications occur, `ReadEnv` reads the user password from the local `.env` file. No global cryptographic keys are stored or derived at this stage.

### 3. Pre-Write Storage Validation (`LocalFileStorageAdapter`)
The storage adapter validates that all target files can be opened for reading/writing and cleans up any leftover `.sdfv.tmp` temporary files from interrupted past runs.

### 4. Work Scheduling & Dispatch (`JobQueue` & `ThreadPool`)
`JobQueue` converts the manifest into individual `VaultJob` units. To prevent concurrent write corruption on individual files, jobs are grouped by file ID so chunks belonging to the same file execute sequentially. Separate file groups are dispatched across a custom `ThreadPool` scaled to available hardware cores (`std::thread::hardware_concurrency()`).

### 5. Per-Chunk Key Derivation (`Aes256GcmEncryptionEngine`)
For **every individual chunk**, the encryption engine generates a cryptographically secure 16-byte random salt using OpenSSL (`RAND_bytes`). It derives a unique 32-byte AES key from the user password and salt using **PBKDF2-HMAC-SHA256 with 100,000 iterations** (`PKCS5_PBKDF2_HMAC`). Derived keys exist exclusively in ephemeral memory during the chunk's encryption and are immediately discarded.

### 6. Nonce Generation & AAD Preparation
A fresh 12-byte random nonce is generated per chunk (`RAND_bytes`). A 34-byte fixed header is structured containing:
- Magic bytes: `SDFV` (4 bytes)
- Format version (`1`), Algorithm ID (`1`), KDF ID (`1`), Flags (`0`)
- KDF Iterations (`100000` as a 32-bit integer)
- Salt Size (`16`), Nonce Size (`12`), Tag Size (`16`) as 16-bit integers
- Plaintext and Ciphertext Sizes as 64-bit integers

The serialized 34-byte header is supplied to OpenSSL EVP as **Additional Authenticated Data (AAD)**, binding the metadata structure to the authentication tag.

### 7. AES-256-GCM Encryption
OpenSSL's EVP interface encrypts the plaintext chunk using **AES-256-GCM**. Upon completion, the cipher produces the ciphertext and a 16-byte authentication tag (`EVP_CTRL_GCM_GET_TAG`).

### 8. Packet Assembly & Staged Storage
The complete binary payload for each chunk is assembled into a single packet:
$$\text{Packet} = \text{Fixed Header (34B)} \parallel \text{Salt (16B)} \parallel \text{Nonce (12B)} \parallel \text{Ciphertext} \parallel \text{Tag (16B)}$$

`LocalFileStorageAdapter::writeChunk` appends this packet sequentially to a temporary file named `<filename>.sdfv.tmp`.

### 9. Atomic File Commit (`commitWrite`)
Once every chunk across every file has processed successfully without errors, the storage adapter iterates through the manifest and performs an atomic filesystem rename (`std::filesystem::rename`), replacing the original plaintext file with `<filename>.sdfv.tmp`. If any job fails (e.g., I/O error or memory failure), `discardWrite` deletes all temporary files, leaving the user's original plaintext files 100% intact.

---

### Decryption Flow
Decryption follows the reverse sequence:
1. `FileChunker` reads the 34-byte header directly from disk to determine chunk boundaries and payload sizes without requiring a prior manifest.
2. For each chunk packet, it extracts the stored 16-byte salt and 12-byte nonce, derives the 32-byte AES key via PBKDF2 (100,000 iterations), and feeds the ciphertext, header AAD, and 16-byte authentication tag into OpenSSL EVP decryption.
3. If the password is wrong or if any bit in the header, salt, ciphertext, or tag was altered, OpenSSL rejects tag verification (`EVP_DecryptFinal_ex` fails). Decryption immediately aborts and discards all temporary staging files, protecting data from partial decryption corruption.

---

### Encryption Pipeline Flowchart

```mermaid
flowchart TD
    A["Plaintext Input Files"] --> B["FileChunker Scans Directory<br/>Partitions files into 1 MB chunks"]
    B --> C["ReadEnv Loads Password<br/>Reads credentials from .env"]
    C --> D["JobQueue & ThreadPool<br/>Groups chunks by file & dispatches workers"]
    
    subgraph PerChunkPipeline ["Per-Chunk Cryptographic Pipeline (Worker Threads)"]
        E["Generate Random 16-Byte Salt<br/>OpenSSL RAND_bytes"] --> F["Key Generation<br/>PBKDF2-HMAC-SHA256 (100,000 iterations)<br/>Password + Salt → 32-Byte Key"]
        F --> G["Generate Random 12-Byte Nonce<br/>OpenSSL RAND_bytes"]
        G --> H["Serialize 34-Byte Header<br/>Magic 'SDFV', sizes & parameters"]
        H --> I["AES-256-GCM Encryption<br/>Header supplied as AAD<br/>Produces Ciphertext + 16-Byte Tag"]
        I --> J["Assemble Encrypted Packet<br/>Header || Salt || Nonce || Ciphertext || Tag"]
    end
    
    D --> PerChunkPipeline
    PerChunkPipeline --> K["Staged Storage Adapter<br/>Append packet to filename.sdfv.tmp"]
    K --> L{"All chunks across<br/>all files successful?"}
    L -->|"Yes"| M["Atomic Filesystem Rename<br/>filename.sdfv.tmp → original filename<br/>Storage Complete"]
    L -->|"No / Error"| N["Discard Staged Files<br/>Delete all .sdfv.tmp files<br/>Original plaintext untouched"]
```

---

## Usage Examples

### 1. Basic CLI Execution

First, ensure your project is built and create your `.env` configuration file:

```bash
# Compile executables
make

# Create password file outside the target directory
echo "VAULT_PASSWORD=MySecretPassword2026!" > .env
```

Create a sample directory with data and encrypt it:

```bash
mkdir -p ./my_sensitive_docs
echo "Confidential project roadmap data" > ./my_sensitive_docs/roadmap.txt
echo "Financial projections for Q3" > ./my_sensitive_docs/finances.txt

# Encrypt the directory
./encrypt_decrypt ./my_sensitive_docs encrypt
```

Output:
```text
Processed 2 file(s) across 2 chunk(s) using aes-256-gcm-pbkdf2-sha256-v1.
```

Inspect the encrypted files (they are now binary packages replaced atomically in-place):

```bash
cat ./my_sensitive_docs/roadmap.txt | head -c 4
# Output: SDFV
```

Decrypt the directory back to plaintext:

```bash
./encrypt_decrypt ./my_sensitive_docs decrypt
```

Output:
```text
Processed 2 file(s) across 2 chunk(s) using aes-256-gcm-pbkdf2-sha256-v1.
```

Verify restored content:

```bash
cat ./my_sensitive_docs/roadmap.txt
# Output: Confidential project roadmap data
```

---

### 2. Interactive Mode

If you run `./encrypt_decrypt` without command-line arguments, it will guide you via interactive terminal prompts:

```bash
./encrypt_decrypt
```

Output prompt:
```text
Enter the directory path: ./my_sensitive_docs
Enter the action (encrypt/decrypt): encrypt
Processed 2 file(s) across 2 chunk(s) using aes-256-gcm-pbkdf2-sha256-v1.
```

---

### 3. Legacy Standalone Helper (`./cryption`)

ParaCrypt also compiles a legacy single-file utility (`cryption`) which accepts a comma-separated `<path>,<action>` string:

```bash
./cryption "./my_sensitive_docs/roadmap.txt,encrypt"
./cryption "./my_sensitive_docs/roadmap.txt,decrypt"
```
