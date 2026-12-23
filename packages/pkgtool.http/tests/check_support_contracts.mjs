// Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source.
import assert from 'node:assert/strict'
import { promises as fs } from 'node:fs'
import path from 'node:path'
import { fileURLToPath } from 'node:url'

const testDirectory = path.dirname(fileURLToPath(import.meta.url))
const packagesRoot = path.resolve(testDirectory, '../..')

async function readJson(relativePath) {
  return JSON.parse(await fs.readFile(
    path.resolve(packagesRoot, relativePath),
    'utf8',
  ))
}

const http = await readJson('pkgtool.http/pkgtool-package.pk3project')
const manager = await readJson('pkgtool.http.manager/pkgtool-package.pk3project')
const supportObjects = http.objects.filter((object) =>
  object.interfaces?.some((entry) => entry.supportContract === true))
const supportInterfaces = supportObjects.flatMap((object) => object.interfaces)
const supportIds = new Set(supportInterfaces.map((entry) => entry.id))
const managerRequirements = manager.objects
  .flatMap((object) => object.requires ?? [])

assert.equal(supportInterfaces.length, 13)
assert.equal(new Set(supportInterfaces.map((entry) => entry.id)).size, 13)
assert.equal(new Set(supportInterfaces.map((entry) => entry.header)).size, 13)
assert.equal(
  supportObjects.every((object) =>
    object.files?.length === 1 &&
    object.files[0].role === 'support-header' &&
    object.files[0].path === object.interfaces[0].header &&
    !object.global_instance &&
    !object.entryFunction),
  true,
)
assert.equal(
  supportInterfaces.every((entry) =>
    entry.group === 'provider' &&
    entry.kind === 'support' &&
    entry.interfaceOnly === true &&
    entry.sourceInterface === false),
  true,
)
assert.deepEqual(
  new Set(managerRequirements
    .filter((entry) => entry.kind === 'support')
    .map((entry) => entry.interface)),
  supportIds,
)
assert.equal(
  managerRequirements.some((entry) =>
    entry.interface === 'pkgtool_http_port_0.1.0' &&
    entry.kind === 'service'),
  true,
)

const managerHeader = await fs.readFile(
  path.resolve(
    packagesRoot,
    'pkgtool.http.manager/include/http_server_manager.h',
  ),
  'utf8',
)
assert.doesNotMatch(managerHeader, /#include "http_server\.h"/)
assert.match(managerHeader, /#include "pkgtool_http_registration\.h"/)

process.stdout.write('HTTP support contracts: 13 PASS\n')
