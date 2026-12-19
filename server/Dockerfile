FROM node:24-alpine
WORKDIR /app
COPY --chmod=0444 package.json package-lock.json ./
RUN npm ci --omit=dev --ignore-scripts --no-audit --no-fund
COPY --chmod=0444 access.mjs ./
USER node
CMD ["node", "access.mjs"]
