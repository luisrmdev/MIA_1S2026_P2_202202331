import axios from 'axios';

// En producción (AWS), define VITE_API_BASE_URL en el entorno.
// Ejemplo: VITE_API_BASE_URL=http://ec2-xx-xx-xx-xx.compute-1.amazonaws.com:8080
export const API_BASE_URL = import.meta.env.VITE_API_BASE_URL || 'http://localhost:8080';

const api = axios.create({
  baseURL: API_BASE_URL
});

export default api;
