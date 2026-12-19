import assert from 'node:assert/strict'
import {once} from 'node:events'
import {request} from 'node:http'
import test from 'node:test'
import {generateKeyPair, SignJWT} from 'jose'
import {verifier} from './access.mjs'

test('only current Cloudflare assertions for the dashboard host and app pass', async t => {
  const config = {CF_TEAM: 'example', CF_AUD: 'a'.repeat(64), OTA_HOST: 'ota.example.org'}
  const pair = await generateKeyPair('RS256')
  assert.throws(() => verifier({}))
  const server = verifier(config, pair.publicKey).listen(0, '127.0.0.1')
  await once(server, 'listening')
  t.after(() => server.close())
  function get(token, host = config.OTA_HOST) {
    return new Promise((resolve, reject) => {
      const headers = {host, 'Cf-Access-Jwt-Assertion': token}
      request({host: '127.0.0.1', port: server.address().port, path: '/verify', headers}, res => {
        res.resume()
        resolve(res.statusCode)
      }).on('error', reject).end()
    })
  }
  const sign = (claims = {}, key = pair.privateKey) => new SignJWT({
    iss: 'https://example.cloudflareaccess.com', aud: [config.CF_AUD], exp: Math.floor(Date.now()/1000) + 120,
    ...claims
  }).setProtectedHeader({alg: 'RS256'}).setIssuedAt().sign(key)
  const valid = await sign()
  assert.equal(await get(valid), 204)
  assert.equal(await get(valid, 'other.example.org'), 403)
  for (const token of ['', 'invalid', await sign({aud: 'another-app'}), await sign({exp: 1}),
                       await sign({iss: 'https://other.cloudflareaccess.com'}), await sign({exp: undefined}),
                       await sign({}, (await generateKeyPair('RS256')).privateKey)])
    assert.equal(await get(token), 403)
})
