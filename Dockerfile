FROM gcc:14 AS core
WORKDIR /build
COPY core/Makefile core/memlab.c ./
RUN make

FROM node:22-alpine
WORKDIR /app
COPY backend/package*.json ./
RUN npm install --omit=dev
COPY backend/src ./src
COPY --from=core /build/memlab-core /core/memlab-core
ENV MEMLAB_CORE_PATH=/core/memlab-core
EXPOSE 3000
CMD ["npm", "start"]
