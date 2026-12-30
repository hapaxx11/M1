/**
 * Parses the release SD-card asset archive and installs files over the M1 RPC API.
 *
 * @license See COPYING.txt for license details.
 */

import {
    RPC_MAX_PAYLOAD,
    RPC_CMD_FILE_DELETE,
    RPC_CMD_FILE_MKDIR,
    RPC_CMD_FILE_WRITE_START,
    RPC_CMD_FILE_WRITE_DATA,
    RPC_CMD_FILE_WRITE_FINISH,
    RPC_CMD_FILE_LIST_ALL,
    RPC_CMD_FILE_LIST_ALL_RESP,
    buildFileDeletePayload,
    buildFileListAllPayload,
    buildFileMkdirPayload,
    buildFileWriteStartPayload,
    buildFileWriteDataPayload,
} from './m1-rpc.js';

export const ASSET_ARCHIVE_MAX_SIZE = 64 * 1024 * 1024;
const MAX_ARCHIVE_FILES = 20000;
const MAX_UNCOMPRESSED_SIZE = 128 * 1024 * 1024;
const MAX_FILE_LIST_ENTRY_SIZE = 265;
const FILE_WRITE_CHUNK_SIZE = RPC_MAX_PAYLOAD - 4;
const FILE_WRITE_TIMEOUT_MS = 15000;
const CP437_HIGH = 'ÇüéâäàåçêëèïîìÄÅÉæÆôöòûùÿÖÜ¢£¥₧ƒ' +
    'áíóúñÑªº¿⌐¬½¼¡«»░▒▓│┤╡╢╖╕╣║╗╝╜╛┐' +
    '└┴┬├─┼╞╟╚╔╩╦╠═╬╧╨╤╥╙╘╒╓╫╪┘┌█▄▌▐▀' +
    'αßΓπΣσµτΦΘΩδ∞φε∩≡±≥≤⌠⌡÷≈°∙·√ⁿ²■ ';

function decodeCp437(bytes) {
    return Array.from(bytes, byte =>
        byte < 0x80 ? String.fromCharCode(byte) : CP437_HIGH[byte - 0x80]
    ).join('');
}

function sdPathKey(path) {
    return decodeCp437(new TextEncoder().encode(path)).toUpperCase();
}

function validateDestination(path, expectedRoot = null) {
    if (typeof path !== 'string' || path.length === 0 || path.includes('\\') || path.includes('\0')) {
        throw new Error('Invalid SD-card destination path');
    }
    const parts = path.split('/');
    const root = parts[0];
    if (parts.length < 2 ||
        (expectedRoot && root !== expectedRoot) ||
        (!expectedRoot && !['IR', 'SubGHz', 'NFC', 'apps'].includes(root)) ||
        parts.some(part => part.length === 0 || part === '.' || part === '..' || part.includes(':')) ||
        new TextEncoder().encode(path).length > 250) {
        throw new Error(`Unsafe SD-card destination: ${path}`);
    }
    return path;
}

const CRC32_TABLE = Uint32Array.from({ length: 256 }, (_, value) => {
    let crc = value;
    for (let bit = 0; bit < 8; bit += 1) {
        crc = (crc & 1) ? (crc >>> 1) ^ 0xEDB88320 : crc >>> 1;
    }
    return crc >>> 0;
});

function crc32(data) {
    let crc = 0xFFFFFFFF;
    for (const byte of data) {
        crc = CRC32_TABLE[(crc ^ byte) & 0xFF] ^ (crc >>> 8);
    }
    return (crc ^ 0xFFFFFFFF) >>> 0;
}

function validateArchivePath(path) {
    if (typeof path !== 'string' || path.length === 0 ||
        path.includes('\\') || path.includes('\0') || path.startsWith('/')) {
        throw new Error('Invalid asset archive path');
    }
    const directory = path.endsWith('/');
    const normalized = directory ? path.slice(0, -1) : path;
    const parts = normalized.split('/');
    if (parts.length < (directory ? 1 : 2) ||
        parts.some(part => part.length === 0 || part === '.' || part === '..' || part.includes(':')) ||
        !['IR', 'SubGHz', 'NFC', 'apps', 'SOURCES'].includes(parts[0])) {
        throw new Error(`Unsafe asset archive path: ${path}`);
    }
    if (!directory && parts[0] !== 'SOURCES') {
        validateDestination(normalized);
    }
    return { path: normalized, directory, root: parts[0] };
}

async function inflateRaw(data, expectedSize, path) {
    let stream;
    try {
        stream = new Blob([data]).stream()
            .pipeThrough(new DecompressionStream('deflate-raw'));
    } catch (error) {
        throw new Error(`ZIP deflate decompression is unavailable: ${error.message}`);
    }
    const reader = stream.getReader();
    const chunks = [];
    let size = 0;
    while (true) {
        const { done, value } = await reader.read();
        if (done) break;
        size += value.length;
        if (size > expectedSize) {
            await reader.cancel();
            throw new Error(`ZIP entry exceeds declared size: ${path}`);
        }
        chunks.push(value);
    }
    const result = new Uint8Array(size);
    let offset = 0;
    for (const chunk of chunks) {
        result.set(chunk, offset);
        offset += chunk.length;
    }
    return result;
}

async function extractEntry(data, view, centralOffset, entry) {
    if (entry.localOffset + 30 > centralOffset ||
        view.getUint32(entry.localOffset, true) !== 0x04034B50) {
        throw new Error(`Invalid ZIP local header: ${entry.path}`);
    }
    const flags = view.getUint16(entry.localOffset + 6, true);
    const method = view.getUint16(entry.localOffset + 8, true);
    const nameLength = view.getUint16(entry.localOffset + 26, true);
    const extraLength = view.getUint16(entry.localOffset + 28, true);
    if (flags !== entry.flags || method !== entry.method ||
        nameLength !== entry.nameBytes.length ||
        entry.localOffset + 30 + nameLength + extraLength > centralOffset) {
        throw new Error(`Invalid ZIP local metadata: ${entry.path}`);
    }
    const localName = data.subarray(
        entry.localOffset + 30,
        entry.localOffset + 30 + nameLength
    );
    if (!localName.every((byte, index) => byte === entry.nameBytes[index])) {
        throw new Error(`ZIP filename mismatch: ${entry.path}`);
    }
    const start = entry.localOffset + 30 + nameLength + extraLength;
    const end = start + entry.compressedSize;
    if (end > centralOffset) {
        throw new Error(`ZIP entry exceeds archive data: ${entry.path}`);
    }
    const compressed = data.subarray(start, end);
    let result;
    if (entry.method === 0) {
        result = compressed;
    } else if (entry.method === 8) {
        result = await inflateRaw(compressed, entry.uncompressedSize, entry.path);
    } else {
        throw new Error(`Unsupported ZIP compression method: ${entry.method}`);
    }
    if (result.length !== entry.uncompressedSize || crc32(result) !== entry.crc) {
        throw new Error(`ZIP size or CRC mismatch: ${entry.path}`);
    }
    return result;
}

export async function parseAssetArchive(data) {
    if (!(data instanceof Uint8Array) || data.length < 22 ||
        data.length > ASSET_ARCHIVE_MAX_SIZE) {
        throw new Error('Invalid SD-card asset archive');
    }
    const view = new DataView(data.buffer, data.byteOffset, data.byteLength);
    const minEndOffset = Math.max(0, data.length - 22 - 0xFFFF);
    let endOffset = -1;
    for (let offset = data.length - 22; offset >= minEndOffset; offset -= 1) {
        if (view.getUint32(offset, true) === 0x06054B50 &&
            offset + 22 + view.getUint16(offset + 20, true) === data.length) {
            endOffset = offset;
            break;
        }
    }
    if (endOffset < 0) throw new Error('Invalid ZIP end-of-central-directory record');

    const disk = view.getUint16(endOffset + 4, true);
    const centralDisk = view.getUint16(endOffset + 6, true);
    const diskEntries = view.getUint16(endOffset + 8, true);
    const entryCount = view.getUint16(endOffset + 10, true);
    const centralSize = view.getUint32(endOffset + 12, true);
    const centralOffset = view.getUint32(endOffset + 16, true);
    if (disk !== 0 || centralDisk !== 0 || diskEntries !== entryCount ||
        entryCount === 0 || entryCount > MAX_ARCHIVE_FILES ||
        centralOffset + centralSize !== endOffset) {
        throw new Error('Unsupported or invalid ZIP directory');
    }

    const decoder = new TextDecoder('utf-8', { fatal: true });
    const seenPaths = new Set();
    const files = [];
    let totalSize = 0;
    let offset = centralOffset;
    for (let index = 0; index < entryCount; index += 1) {
        if (offset + 46 > endOffset || view.getUint32(offset, true) !== 0x02014B50) {
            throw new Error('Invalid ZIP central directory entry');
        }
        const flags = view.getUint16(offset + 8, true);
        const method = view.getUint16(offset + 10, true);
        const crc = view.getUint32(offset + 16, true);
        const compressedSize = view.getUint32(offset + 20, true);
        const uncompressedSize = view.getUint32(offset + 24, true);
        const nameLength = view.getUint16(offset + 28, true);
        const extraLength = view.getUint16(offset + 30, true);
        const commentLength = view.getUint16(offset + 32, true);
        const startDisk = view.getUint16(offset + 34, true);
        const localOffset = view.getUint32(offset + 42, true);
        const recordEnd = offset + 46 + nameLength + extraLength + commentLength;
        if (recordEnd > endOffset || startDisk !== 0 ||
            [compressedSize, uncompressedSize, localOffset].includes(0xFFFFFFFF) ||
            (flags & 1) !== 0 || ![0, 8].includes(method)) {
            throw new Error('Unsupported or invalid ZIP entry');
        }
        const nameBytes = data.subarray(offset + 46, offset + 46 + nameLength);
        const name = decoder.decode(nameBytes);
        const normalized = validateArchivePath(name);
        const pathKey = normalized.path.toLowerCase();
        if (seenPaths.has(pathKey)) {
            throw new Error(`Duplicate ZIP path: ${normalized.path}`);
        }
        seenPaths.add(pathKey);
        totalSize += uncompressedSize;
        if (totalSize > MAX_UNCOMPRESSED_SIZE) {
            throw new Error('Asset archive expands beyond the supported size limit');
        }
        const entry = {
            path: normalized.path,
            root: normalized.root,
            directory: normalized.directory,
            flags,
            method,
            crc,
            compressedSize,
            uncompressedSize,
            localOffset,
            nameBytes,
        };
        const fileData = await extractEntry(data, view, centralOffset, entry);
        if (!normalized.directory && normalized.root !== 'SOURCES') {
            files.push({ path: normalized.path, data: fileData });
        }
        offset = recordEnd;
    }
    if (offset !== endOffset || files.length === 0) {
        throw new Error('Invalid or empty asset archive');
    }
    return files;
}

function parseDirectoryListing(payload, expectedDirectory) {
    if (!(payload instanceof Uint8Array)) {
        throw new Error('Invalid SD-card directory listing');
    }
    const pathEnd = payload.indexOf(0);
    if (pathEnd < 0) throw new Error('Invalid SD-card directory listing path');
    const responsePath = new TextDecoder('utf-8', { fatal: true })
        .decode(payload.subarray(0, pathEnd))
        .replaceAll('\\', '/')
        .toLowerCase();
    const expectedPath = `0:/${expectedDirectory}`.toLowerCase();
    if (responsePath !== expectedPath) {
        throw new Error(`Unexpected SD-card directory listing: ${responsePath}`);
    }
    if (payload.length >= RPC_MAX_PAYLOAD - MAX_FILE_LIST_ENTRY_SIZE) {
        throw new Error(`SD-card directory listing may be truncated: ${expectedDirectory}`);
    }

    const names = new Set();
    let offset = pathEnd + 1;
    while (offset < payload.length) {
        if (offset + 10 > payload.length) {
            throw new Error(`Invalid SD-card directory listing entry: ${expectedDirectory}`);
        }
        const type = payload[offset];
        if (type !== 0 && type !== 1) {
            throw new Error(`Invalid SD-card directory entry type: ${expectedDirectory}`);
        }
        const nameStart = offset + 9;
        const nameEnd = payload.indexOf(0, nameStart);
        if (nameEnd < 0) {
            throw new Error(`Invalid SD-card directory entry name: ${expectedDirectory}`);
        }
        const name = decodeCp437(payload.subarray(nameStart, nameEnd));
        if (name.length === 0 || name === '.' || name === '..' ||
            name.includes('/') || name.includes('\\') || name.includes(':') ||
            names.has(name)) {
            throw new Error(`Invalid SD-card directory entry: ${expectedDirectory}`);
        }
        names.add(name);
        offset = nameEnd + 1;
    }
    return names;
}

function validateInstallFiles(files) {
    if (!Array.isArray(files) || files.length === 0) {
        throw new Error('No files selected for installation');
    }
    const seenPaths = new Set();
    return files.map(file => {
        const path = validateDestination(file?.path);
        if (!(file.data instanceof Uint8Array) || seenPaths.has(path)) {
            throw new Error(`Invalid or duplicate install file: ${path}`);
        }
        seenPaths.add(path);
        return { path, data: file.data };
    });
}

async function listDirectoryIncludingHidden(sendCommand, directory) {
    try {
        return await sendCommand(
            RPC_CMD_FILE_LIST_ALL,
            buildFileListAllPayload(directory),
            RPC_CMD_FILE_LIST_ALL_RESP
        );
    } catch (error) {
        if (/NACK: Unknown command/i.test(error?.message ?? '')) {
            throw new Error(
                'Update the M1 firmware before installing assets; safe hidden/system-file checks are unsupported.'
            );
        }
        throw error;
    }
}

export async function installDataFiles(
    files,
    sendCommand,
    onProgress = () => {},
    confirmOverwrite = async () => false
) {
    const validatedFiles = validateInstallFiles(files);
    const directories = new Set();
    for (const { path } of validatedFiles) {
        const parts = path.split('/');
        for (let index = 1; index < parts.length; index += 1) {
            directories.add(parts.slice(0, index).join('/'));
        }
    }
    const orderedDirectories = [...directories].sort((a, b) => {
        const depth = a.split('/').length - b.split('/').length;
        return depth || (a < b ? -1 : a > b ? 1 : 0);
    });
    await listDirectoryIncludingHidden(sendCommand, '');
    for (const directory of orderedDirectories) {
        await sendCommand(RPC_CMD_FILE_MKDIR, buildFileMkdirPayload(directory));
    }

    const existingPaths = new Set();
    for (const directory of orderedDirectories) {
        const response = await listDirectoryIncludingHidden(sendCommand, directory);
        for (const name of parseDirectoryListing(response.payload, directory)) {
            existingPaths.add(`${sdPathKey(directory)}/${name.toUpperCase()}`);
        }
    }
    const existingFiles = validatedFiles.filter(file => existingPaths.has(sdPathKey(file.path)));
    const overwriteExisting = existingFiles.length > 0 &&
        await confirmOverwrite(existingFiles.length) === true;
    const pendingFiles = validatedFiles.filter(file =>
        overwriteExisting || !existingPaths.has(sdPathKey(file.path))
    );
    const overwrittenFiles = overwriteExisting ? existingFiles.length : 0;
    const skippedFiles = existingFiles.length - overwrittenFiles;
    const pendingBytes = pendingFiles.reduce((sum, file) => sum + file.data.length, 0);

    let completedBytes = 0;
    for (const file of pendingFiles) {
        let writeStarted = false;
        try {
            await sendCommand(
                RPC_CMD_FILE_WRITE_START,
                buildFileWriteStartPayload(file.data.length, file.path)
            );
            writeStarted = true;
            for (let offset = 0; offset < file.data.length; offset += FILE_WRITE_CHUNK_SIZE) {
                const chunk = file.data.subarray(
                    offset,
                    Math.min(offset + FILE_WRITE_CHUNK_SIZE, file.data.length)
                );
                await sendCommand(
                    RPC_CMD_FILE_WRITE_DATA,
                    buildFileWriteDataPayload(offset, chunk),
                    null,
                    FILE_WRITE_TIMEOUT_MS
                );
                completedBytes += chunk.length;
                onProgress({
                    completedBytes,
                    totalBytes: pendingBytes,
                    path: file.path,
                    skippedFiles,
                });
            }
            await sendCommand(
                RPC_CMD_FILE_WRITE_FINISH,
                null,
                null,
                FILE_WRITE_TIMEOUT_MS
            );
            writeStarted = false;
        } catch (error) {
            if (writeStarted) {
                const cleanupErrors = [];
                try {
                    await sendCommand(
                        RPC_CMD_FILE_WRITE_FINISH,
                        null,
                        null,
                        FILE_WRITE_TIMEOUT_MS
                    );
                } catch (cleanupError) {
                    cleanupErrors.push(cleanupError.message);
                }
                try {
                    await sendCommand(
                        RPC_CMD_FILE_DELETE,
                        buildFileDeletePayload(file.path)
                    );
                } catch (cleanupError) {
                    cleanupErrors.push(cleanupError.message);
                }
                if (cleanupErrors.length > 0) {
                    throw new Error(`${error.message}; incomplete file cleanup failed: ${cleanupErrors.join('; ')}`);
                }
            }
            throw error;
        }
    }
    onProgress({
        completedBytes: pendingBytes,
        totalBytes: pendingBytes,
        path: null,
        skippedFiles,
        overwrittenFiles,
    });
    return {
        installedFiles: pendingFiles.length - overwrittenFiles,
        overwrittenFiles,
        skippedFiles,
    };
}
