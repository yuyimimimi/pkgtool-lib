// Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source.
/**
 * @file http2_interop_client.mjs
 * @brief Exercises the h2c fixture with Node's independent built-in HTTP/2 client.
 */
import http2 from 'node:http2';

const port = Number(process.argv[2]);
const host = process.argv[3] ?? '127.0.0.1';
if (!Number.isInteger(port) || port <= 0 || port > 65535) {
  throw new Error('usage: node http2_interop_client.mjs <port> [host]');
}

/**
 * Performs one request and resolves its complete response.
 *
 * @param {http2.ClientHttp2Session} session Client session.
 * @param {string} method HTTP method.
 * @param {string} path Request path.
 * @param {Buffer|null} requestBody Body.
 * @returns {Promise<{status: number, body: Buffer, trailers: object}>} Response.
 */
function request(session, method, path, requestBody = null) {
  return new Promise((resolve, reject) => {
    const stream = session.request({
      ':method': method,
      ':path': path,
      'content-type': 'application/octet-stream'
    });
    const chunks = [];
    let status = 0;
    let trailers = {};
    stream.on('response', (headers) => {
      status = Number(headers[':status']);
    });
    stream.on('trailers', (headers) => {
      trailers = headers;
    });
    stream.on('data', (chunk) => {
      chunks.push(Buffer.from(chunk));
    });
    stream.on('error', reject);
    stream.on('end', () => {
      resolve({ status, body: Buffer.concat(chunks), trailers });
    });
    if (requestBody !== null) {
      stream.end(requestBody);
    } else {
      stream.end();
    }
  });
}

const session = http2.connect(`http://${host}:${port}`);
session.on('error', (error) => {
  console.error(error);
  process.exitCode = 1;
});

try {
  const getResponse = await request(session, 'GET', '/interop');
  if (getResponse.status !== 200 ||
      !getResponse.body.equals(Buffer.from('node-h2'))) {
    throw new Error('GET response mismatch');
  }
  const echoBody = Buffer.from('node-http2-echo');
  const echoResponse = await request(
    session, 'POST', '/interop-echo', echoBody);
  if (echoResponse.status !== 200 ||
      !echoResponse.body.equals(echoBody)) {
    throw new Error('POST response mismatch');
  }
  const trailerResponse = await request(
    session, 'GET', '/interop-trailers');
  if (trailerResponse.status !== 200 ||
      !trailerResponse.body.equals(Buffer.from('trailer-body')) ||
      trailerResponse.trailers['x-interop-checksum'] !== '1234' ||
      trailerResponse.trailers['x-interop-complete'] !== 'yes') {
    throw new Error('trailer response mismatch');
  }
} finally {
  session.close();
}
