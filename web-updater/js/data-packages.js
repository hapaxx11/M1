/**
 * Validates published SD-card bundles and installs files over the M1 RPC API.
 *
 * @license See COPYING.txt for license details.
 */

import {
    computeSHA256,
    downloadAsset,
} from './github-releases.js';
import {
    RPC_MAX_PAYLOAD,
    RPC_CMD_FILE_DELETE,
    RPC_CMD_FILE_MKDIR,
    RPC_CMD_FILE_WRITE_START,
    RPC_CMD_FILE_WRITE_DATA,
    RPC_CMD_FILE_WRITE_FINISH,
    buildFileDeletePayload,
    buildFileMkdirPayload,
    buildFileWriteStartPayload,
    buildFileWriteDataPayload,
} from './m1-rpc.js';

export const DATA_BUNDLE_VERSION = 1;
export const DATA_BUNDLE_MAX_SIZE = 32 * 1024 * 1024;
export const DATA_PACKAGE_ROOTS = Object.freeze({
    ir: 'IR',
    subghz: 'SubGHz',
});

const DATA_MANIFEST_URL = 'data/packages.json';
const DATA_BUNDLE_MAGIC = [0x4D, 0x31, 0x50, 0x4B];
const DATA_BUNDLE_HEADER_SIZE = 9;
const MAX_MANIFEST_SIZE = 2 * 1024 * 1024;
const MAX_PACKAGE_FILES = 20000;
const FILE_WRITE_CHUNK_SIZE = RPC_MAX_PAYLOAD - 4;
const FILE_WRITE_TIMEOUT_MS = 15000;

function validateAsset(asset, pageUrl, packageId) {
    const expectedNames = {
        ir: 'ir-database.m1pack',
        subghz: 'subghz-data.m1pack',
    };
    if (!asset ||
        asset.name !== expectedNames[packageId] ||
        typeof asset.downloadUrl !== 'string' ||
        !asset.downloadUrl.startsWith('data/') ||
        asset.downloadUrl.includes('\\') ||
        asset.downloadUrl.split('/').some(part => part === '.' || part === '..') ||
        !Number.isSafeInteger(asset.fileCount) || asset.fileCount <= 0 ||
        !Number.isSafeInteger(asset.size) || asset.size <= 0 ||
        asset.size > DATA_BUNDLE_MAX_SIZE ||
        typeof asset.sha256 !== 'string' || !/^[0-9a-f]{64}$/.test(asset.sha256)) {
        throw new Error(`Invalid data package manifest: incomplete ${packageId} package`);
    }

    const downloadUrl = new URL(asset.downloadUrl, pageUrl);
    if (downloadUrl.origin !== pageUrl.origin) {
        throw new Error('Invalid data package manifest: downloads must be same-origin');
    }
}

export function validateDataPackageManifest(payload) {
    if (!payload || payload.version !== DATA_BUNDLE_VERSION || !payload.packages) {
        throw new Error('Invalid data package manifest: unsupported format');
    }
    const pageUrl = new URL(globalThis.location?.href || 'https://pages.invalid/');
    for (const packageId of Object.keys(DATA_PACKAGE_ROOTS)) {
        validateAsset(payload.packages[packageId], pageUrl, packageId);
    }
    return payload.packages;
}

export async function fetchDataPackages(manifestUrl = DATA_MANIFEST_URL) {
    const response = await fetch(manifestUrl, { cache: 'no-cache' });
    if (!response.ok) {
        throw new Error(`Data package manifest error: ${response.status} ${response.statusText}`);
    }
    return validateDataPackageManifest(await response.json());
}

export async function downloadDataPackage(asset, onProgress = null) {
    const data = await downloadAsset(asset.downloadUrl, onProgress, asset.name);
    if (data.length !== asset.size) {
        throw new Error(`Data package size mismatch: expected ${asset.size}, received ${data.length}`);
    }
    const digest = await computeSHA256(data);
    if (!digest) {
        throw new Error('SHA-256 verification is unavailable in this browser');
    }
    if (digest !== asset.sha256) {
        throw new Error('Data package SHA-256 mismatch; the package will not be installed');
    }
    return data;
}

function validateDestination(path, expectedRoot = null) {
    if (typeof path !== 'string' || path.length === 0 || path.includes('\\') || path.includes('\0')) {
        throw new Error('Invalid SD-card destination path');
    }
    const parts = path.split('/');
    const root = parts[0];
    if (parts.length < 2 ||
        (expectedRoot && root !== expectedRoot) ||
        (!expectedRoot && ![...Object.values(DATA_PACKAGE_ROOTS), 'apps'].includes(root)) ||
        parts.some(part => part.length === 0 || part === '.' || part === '..' || part.includes(':')) ||
        new TextEncoder().encode(path).length > 250) {
        throw new Error(`Unsafe SD-card destination: ${path}`);
    }
    return path;
}

export function parseDataBundle(data, packageId) {
    const root = DATA_PACKAGE_ROOTS[packageId];
    if (!root || !(data instanceof Uint8Array) ||
        data.length < DATA_BUNDLE_HEADER_SIZE || data.length > DATA_BUNDLE_MAX_SIZE) {
        throw new Error('Invalid data package bundle');
    }
    if (!DATA_BUNDLE_MAGIC.every((byte, index) => data[index] === byte)) {
        throw new Error('Invalid data package bundle signature');
    }

    const view = new DataView(data.buffer, data.byteOffset, data.byteLength);
    const version = view.getUint8(4);
    const manifestSize = view.getUint32(5, true);
    if (version !== DATA_BUNDLE_VERSION || manifestSize === 0 ||
        manifestSize > MAX_MANIFEST_SIZE ||
        DATA_BUNDLE_HEADER_SIZE + manifestSize > data.length) {
        throw new Error('Invalid data package bundle header');
    }

    let manifest;
    try {
        const text = new TextDecoder('utf-8', { fatal: true }).decode(
            data.subarray(DATA_BUNDLE_HEADER_SIZE, DATA_BUNDLE_HEADER_SIZE + manifestSize)
        );
        manifest = JSON.parse(text);
    } catch (error) {
        throw new Error(`Invalid data package manifest: ${error.message}`);
    }
    if (manifest?.format !== DATA_BUNDLE_VERSION ||
        !Array.isArray(manifest.files) ||
        manifest.files.length === 0 ||
        manifest.files.length > MAX_PACKAGE_FILES) {
        throw new Error('Invalid data package manifest contents');
    }

    const payloadStart = DATA_BUNDLE_HEADER_SIZE + manifestSize;
    const payload = data.subarray(payloadStart);
    const seenPaths = new Set();
    let expectedOffset = 0;
    const files = manifest.files.map(entry => {
        const path = validateDestination(entry?.path, root);
        if (seenPaths.has(path) ||
            !Number.isSafeInteger(entry.offset) || entry.offset !== expectedOffset ||
            !Number.isSafeInteger(entry.size) || entry.size < 0 ||
            entry.size > payload.length - expectedOffset) {
            throw new Error(`Invalid data package file entry: ${path}`);
        }
        seenPaths.add(path);
        const fileData = payload.subarray(expectedOffset, expectedOffset + entry.size);
        expectedOffset += entry.size;
        return { path, data: fileData };
    });

    if (expectedOffset !== payload.length) {
        throw new Error('Invalid data package payload length');
    }
    return files;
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

export async function installDataFiles(files, sendCommand, onProgress = () => {}) {
    const validatedFiles = validateInstallFiles(files);
    const totalBytes = validatedFiles.reduce((sum, file) => sum + file.data.length, 0);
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
    for (const directory of orderedDirectories) {
        await sendCommand(RPC_CMD_FILE_MKDIR, buildFileMkdirPayload(directory));
    }

    let completedBytes = 0;
    for (const file of validatedFiles) {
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
                    totalBytes,
                    path: file.path,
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
    onProgress({ completedBytes: totalBytes, totalBytes, path: null });
}
