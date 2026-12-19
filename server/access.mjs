import {createServer} from 'node:http'
import {createRemoteJWKSet, jwtVerify} from 'jose'

// nginx forwards just the Host and the Access assertion on its loopback interface.
export function verifier({CF_TEAM: team, CF_AUD: audience, OTA_HOST: host}, keys) {
  if (!/^[a-z0-9][a-z0-9-]{0,61}$/.test(team || '') || !/^[a-f0-9]{64}$/.test(audience || '') ||
      !/^[a-z0-9.-]+$/.test(host || '')) throw new Error('Invalid Cloudflare Access configuration')
  const issuer = 'https://' + team + '.cloudflareaccess.com'
  const jwks = keys || createRemoteJWKSet(new URL(issuer + '/cdn-cgi/access/certs'), {timeoutDuration: 4000})
  return createServer(async (req, res) => {
    if (req.url === '/healthz') return res.writeHead(204).end()
    const token = req.headers['cf-access-jwt-assertion']
    if (req.url !== '/verify' || req.headers.host !== host || !token || token.length > 8192)
      return res.writeHead(403).end()
    try {
      await jwtVerify(token, jwks, {algorithms: ['RS256'], issuer, audience, requiredClaims: ['exp', 'iat']})
      res.writeHead(204).end()
    } catch {
      res.writeHead(403).end()
    }
  })
}

if (import.meta.main) verifier(process.env).listen(8081, '127.0.0.1')
