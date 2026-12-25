FROM nginx:alpine

ENV PORT=8080

COPY index.html style.css app.js /usr/share/nginx/html/
COPY nginx.conf.template /etc/nginx/templates/default.conf.template

EXPOSE 8080
