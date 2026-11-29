/*
 *  PyModulePyCommon.cpp
 *  PyRIDE
 *
 *  Created by Xun Wang on 16/12/13.
 *  Copyright 2013 Galaxy Network. All rights reserved.
 *
 */
#include <arpa/inet.h>

#ifdef DEFINE_COMMON_PYMODULE_METHODS
{"declare", (PyCFunction)PyModule_declare, METH_NOARGS,
 "Declare the robot to all available PyRIDE remote clients."},
{"disconnect", (PyCFunction)PyModule_disconnect,
     METH_VARARGS | METH_KEYWORDS,
     "Disconnect PyRIDE one or all consoles."},
    {"takeCameraSnapshot", (PyCFunction)PyModule_TakeCameraSnapshot,
     METH_VARARGS | METH_KEYWORDS, "Use robot camera to take a snapshot."},
    {"getMyIPAddress", (PyCFunction)PyModule_GetMyIPAddress, METH_NOARGS,
     "Get the current robot IP address."},
    {"updateOperationalStatus", (PyCFunction)PyModule_UpdateOperationalStatus,
     METH_VARARGS | METH_KEYWORDS,
     "Dispatch robot operational data to PyRIDE consoles."},
    {"updateRobotTelemetry", (PyCFunction)PyModule_UpdateRobotTelemetry,
     METH_VARARGS | METH_KEYWORDS, "Dispatch robot telemetry data."},
    {"listCurrentUsers", (PyCFunction)PyModule_ListCurrentUsers, METH_NOARGS,
     "List all users who are currently log on the robot."},
    {"listAllUsers", (PyCFunction)PyModule_ListAllUsers, METH_NOARGS,
     "List all users on the robot."},
    {"blockRemoteExclusiveControl",
     (PyCFunction)PyModule_BlockRemoteExclusiveControl,
     METH_VARARGS | METH_KEYWORDS,
     "Block or unblock remote client exclusive control of the robot."},
    {"saveConfiguration", (PyCFunction)PyModule_SaveConfiguration, METH_NOARGS,
     "Save the current PyRIDE configuration."},
    {"addUser", (PyCFunction)PyModule_AddUser, METH_VARARGS | METH_KEYWORDS,
     "Add a new user on the robot."},
    {"removeUser", (PyCFunction)PyModule_RemoveUser, METH_VARARGS | METH_KEYWORDS,
     "Remove an existing user on the robot."},
    {"changeUserPassword", (PyCFunction)PyModule_ChangeUserPassword,
     METH_VARARGS | METH_KEYWORDS,
     "Change the password of an existing user on the robot."},
    {"addTimer", (PyCFunction)PyModule_AddTimer, METH_VARARGS | METH_KEYWORDS,
     "Add a new timer object."},
    {"isTimerRunning", (PyCFunction)PyModule_IsTimerRunning,
     METH_VARARGS | METH_KEYWORDS,
     "Check a timer with ID is still running."},
    {"isTimerExecuting", (PyCFunction)PyModule_IsTimerExecuting,
     METH_VARARGS | METH_KEYWORDS,
     "Check a timer with ID is still executing."},
    {"removeTimer", (PyCFunction)PyModule_RemoveTimer,
     METH_VARARGS | METH_KEYWORDS, "Remove a timer object with ID."},
    {"removeAllTimers", (PyCFunction)PyModule_RemoveAllTimers, METH_NOARGS,
     "Remove all timer objects."},
    {"listActiveVideoObjects", (PyCFunction)PyModule_ActiveVideoObjects,
     METH_NOARGS, "List the ID of all active video objects."},
    {"dispatchVideoTo", (PyCFunction)PyModule_DispatchVideoData,
     METH_VARARGS | METH_KEYWORDS,
     "Send image data from a video object to a specific remote host."},
    {"stopVideoStream", (PyCFunction)PyModule_StopVideoStream,
     METH_VARARGS | METH_KEYWORDS,
     "Stop image data streaming from a video object to all remote hosts."},
    {"listVideoStreamDestinations",
     (PyCFunction)PyModule_ListVideoDestinations,
     METH_VARARGS | METH_KEYWORDS,
     "List the remote hosts that a video object is currently sending to."},
    {"refreshVideoLease", (PyCFunction)PyModule_RefreshVideoLease,
     METH_VARARGS | METH_KEYWORDS,
     "Refresh an existing video destination lease without recreating it."},
    {"dispatchAudioTo", (PyCFunction)PyModule_DispatchAudioData,
     METH_VARARGS | METH_KEYWORDS,
     "Send image data from audio object to a specific remote host."},
#undef DEFINE_COMMON_PYMODULE_METHODS
#endif

#ifdef INCLUDE_COMMON_PYMODULE_MEHTODS

#ifndef PYRIDE_ROBOT_MODEL
#error You must define PYRIDE_ROBOT_MODEL macro first!
#endif

    /*
     *  Common static methods in PyRIDE Python robot extension module
     *
     */
    /** @name Remote Client Access Functions
     *
     */
    /**@{*/
    static PyObject *PyModule_declare(PyObject *self) {
  (void)self;
  ServerDataProcessor::instance()->discoverConsoles();
  Py_RETURN_NONE;
}

/*! \typedef disconnect( username )
 *  \memberof ROBOT_MODEL_DOXYGEN.
 *  \brief Disconnect all remote clients.
 *  \param str username. Optional name of an online user to be disconnected. If
 * no username is provided. All connected clients will be disconnected. \return
 * None
 */
static const char *kDisconnectKWlist[] = {"username", NULL};

static PyObject *PyModule_disconnect(PyObject *self, PyObject *args,
                                     PyObject *keywds) {
  (void)self;
  char *username = NULL;

  if (!PyArg_ParseTupleAndKeywords(args, keywds, "|s",
                                   const_cast<char **>(kDisconnectKWlist),
                                   &username)) {
    // PyArg_ParseTuple will set the error status.
    return NULL;
  }

  SOCKET_T fd = INVALID_SOCKET;
  if (username) {
    if (AppConfigManager::instance()->getOnlineUserClientFD(username, fd)) {
      ServerDataProcessor::instance()->disconnectConsole(fd);
    } else {
      PyErr_Format(PyExc_ValueError,
                   "Py%s.disconnect: user '%s' is not online!",
                   PYRIDE_ROBOT_MODEL, username);
      return NULL;
    }
  } else {
    ServerDataProcessor::instance()->disconnectConsoles();
  }
  Py_RETURN_NONE;
}

/*! \typedef blockRemoteExclusiveControl( toblock )
 *  \memberof ROBOT_MODEL_DOXYGEN.
 *  \brief Block or unblock exclusive control of connected remote clients.
 *
 *  Allow or block the exclusive control right of remote clients. If a client
 *  has already taken the exclusive control, the control right will be revoked
 *  when the input is set to True.
 *  \param bool toblock. True for block; False for unblock.
 *  \return None
 */
static const char *kBlockRemoteExclusiveControlKWlist[] = {"block", NULL};

static PyObject *PyModule_BlockRemoteExclusiveControl(PyObject *self,
                                                      PyObject *args,
                                                      PyObject *keywds) {
  (void)self;
  PyObject *isYesObj = NULL;

  if (!PyArg_ParseTupleAndKeywords(args, keywds, "O",
                                   const_cast<char **>(
                                       kBlockRemoteExclusiveControlKWlist),
                                   &isYesObj)) {
    // PyArg_ParseTuple will set the error status.
    return NULL;
  }
  if (!PyBool_Check(isYesObj)) {
    PyErr_Format(
        PyExc_ValueError,
        "Py%s.blockRemoteExclusiveControl: the parameter must be a boolean!",
        PYRIDE_ROBOT_MODEL);
    return NULL;
  }
  ServerDataProcessor::instance()->blockRemoteExclusiveControl(
      PyObject_IsTrue(isYesObj));
  Py_RETURN_NONE;
}

/*! \typedef updateOperationalStatus(op_state, op_text)
 *  \memberof ROBOT_MODEL_DOXYGEN.
 *  \brief Send robot operational status notification to all connected remote
 * clients. \param int op_state. Must be a positive integer representing the
 * operational status. \param str op_text. Optional text for the operational
 * status. \return None. \note For pre allocated operational status ID, check
 * constants.py.
 */
/**@}*/
static const char *kUpdateOperationalStatusKWlist[] = {"state", "data", NULL};

static PyObject *PyModule_UpdateOperationalStatus(PyObject *self,
                                                  PyObject *args,
                                                  PyObject *keywds) {
  (void)self;
  int state;
  char *dataStr = NULL;

  if (!PyArg_ParseTupleAndKeywords(args, keywds, "i|s",
                                   const_cast<char **>(
                                       kUpdateOperationalStatusKWlist),
                                   &state, &dataStr)) {
    // PyArg_ParseTuple will set the error status.
    return NULL;
  }
  if (state < 0 || state > 4) {
    PyErr_Format(PyExc_ValueError,
                 "Py%s.updateOperationalStatus: invalid status %d!",
                 PYRIDE_ROBOT_MODEL, state);
    return NULL;
  }
  if (dataStr) {
    ServerDataProcessor::instance()->updateOperationalStatus(
        (RobotOperationalState)state, dataStr, (int)strlen(dataStr));
  } else {
    ServerDataProcessor::instance()->updateOperationalStatus(
        (RobotOperationalState)state);
  }

  Py_RETURN_NONE;
}

/** @name Miscellaneous Functions
 *
 */
/**@{*/
/*! \typedef takeCameraSnapshot( all_camera )
 *  \memberof ROBOT_MODEL_DOXYGEN.
 *  \brief Take a snapshot for the robot camera(s)
 *  \param bool all_camera. Take a snapshot from all available cameras.
 *  \return None
 *  \note Image(s) taken from the robot camera(s) will be saved in <b>{robot
 * home directory}/recordings/cameras</b> directory on the ROBOT_MODEL_DOXYGEN.
 */
static const char *kTakeCameraSnapshotKWlist[] = {"take_all", NULL};

static PyObject *PyModule_TakeCameraSnapshot(PyObject *self, PyObject *args,
                                             PyObject *keywds) {
  (void)self;
  PyObject *takeAllObj = NULL;

  if (!PyArg_ParseTupleAndKeywords(args, keywds, "|O",
                                   const_cast<char **>(
                                       kTakeCameraSnapshotKWlist),
                                   &takeAllObj)) {
    // PyArg_ParseTuple will set the error status.
    return NULL;
  }
  if (takeAllObj && !PyBool_Check(takeAllObj)) {
    PyErr_Format(PyExc_ValueError,
                 "Py%s.takeCameraSnapshot: the parameter must be a boolean!",
                 PYRIDE_ROBOT_MODEL);
    return NULL;
  }

  ServerDataProcessor::instance()->takeCameraSnapshot(
      (takeAllObj && PyObject_IsTrue(takeAllObj)));
  Py_RETURN_NONE;
}

/*! \typedef getMyIPAddress()
 *  \memberof ROBOT_MODEL_DOXYGEN.
 *  \brief Get the IP address of the robot.
 *  \return The robot IP address in text.
 */
/**@}*/
static PyObject *PyModule_GetMyIPAddress(PyObject *self) {
  (void)self;
  struct in_addr myaddr;
  myaddr.s_addr = ntohl(ServerDataProcessor::instance()->getMyIPAddress());
  if (myaddr.s_addr) {
    return Py_BuildValue("s", inet_ntoa(myaddr));
  } else {
    Py_RETURN_NONE;
  }
}

static const char *kUpdateRobotTelemetryKWlist[] = {"x", "y", "theta", NULL};

static PyObject *PyModule_UpdateRobotTelemetry(PyObject *self, PyObject *args,
                                               PyObject *keywds) {
  (void)self;
  float pos_x, pos_y, pos_theta;

  if (!PyArg_ParseTupleAndKeywords(args, keywds, "fff",
                                   const_cast<char **>(
                                       kUpdateRobotTelemetryKWlist),
                                   &pos_x, &pos_y, &pos_theta)) {
    // PyArg_ParseTuple will set the error status.
    return NULL;
  }

  ServerDataProcessor::instance()->updateRobotTelemetry(pos_x, pos_y,
                                                        pos_theta);

  Py_RETURN_NONE;
}

/** @name Remote Client User Management Functions
 *
 */
/**@{*/
/*! \typedef listCurrentUsers()
 *  \memberof ROBOT_MODEL_DOXYGEN.
 *  \brief Return a list of users who are currently logged in through remote
 * clients.
 *
 *  \return A list of user names.
 */
static PyObject *PyModule_ListCurrentUsers(PyObject *self) {
  (void)self;
  std::vector<std::string> userList;

  int nofusers = AppConfigManager::instance()->listCurrentUsers(userList);

  PyObject *retList = PyList_New(nofusers);
  PyObject *item = NULL;
  for (int i = 0; i < nofusers; i++) {
    item = Py_BuildValue("s", userList[i].c_str());
    PyList_SetItem(retList, i, item);
  }
  return retList;
}

/*! \typedef listAllUsers()
 *  \memberof ROBOT_MODEL_DOXYGEN.
 *  \brief Return a list of users who can log in remotely.
 *
 *  \return A list of user names.
 */
static PyObject *PyModule_ListAllUsers(PyObject *self) {
  (void)self;
  std::vector<std::string> userList;

  int nofusers = AppConfigManager::instance()->listAllUsers(userList);

  PyObject *retList = PyList_New(nofusers);
  PyObject *item = NULL;
  for (int i = 0; i < nofusers; i++) {
    item = Py_BuildValue("s", userList[i].c_str());
    PyList_SetItem(retList, i, item);
  }
  return retList;
}

/*! \typedef saveConfiguration()
 *  \memberof ROBOT_MODEL_DOXYGEN.
 *  \brief Save the current user access configuration.
 *
 *  \return None.
 */
static PyObject *PyModule_SaveConfiguration(PyObject *self) {
  (void)self;
  AppConfigManager::instance()->saveConfig();
  Py_RETURN_NONE;
}

/*! \typedef addUser(user_name, user_password)
 *  \memberof ROBOT_MODEL_DOXYGEN.
 *  \brief Add a new remote user into the system.
 *  \param str user_name.
 *  \param str user_password.
 *  \return None.
 */
static const char *kAddUserKWlist[] = {"name", "password", NULL};

static PyObject *PyModule_AddUser(PyObject *self, PyObject *args,
                                  PyObject *keywds) {
  (void)self;
  char *nameStr = NULL;
  char *passwordStr = NULL;

  if (!PyArg_ParseTupleAndKeywords(args, keywds, "ss",
                                   const_cast<char **>(kAddUserKWlist),
                                   &nameStr, &passwordStr)) {
    // PyArg_ParseTuple will set the error status.
    return NULL;
  }
  if (!AppConfigManager::instance()->addUser(nameStr, passwordStr)) {
    PyErr_Format(PyExc_ValueError,
                 "Py%s.addUser: invalid user name and password combination."
                 "Choose a different name or password, make sure password is "
                 "longer than four characters.",
                 PYRIDE_ROBOT_MODEL);
    return NULL;
  }
  Py_RETURN_NONE;
}

/*! \typedef removeUser(user_name)
 *  \memberof ROBOT_MODEL_DOXYGEN.
 *  \brief Remove an existing remote user from the system.
 *  \param str user_name name.
 *  \return None.
 */
static const char *kRemoveUserKWlist[] = {"name", NULL};

static PyObject *PyModule_RemoveUser(PyObject *self, PyObject *args,
                                     PyObject *keywds) {
  (void)self;
  char *nameStr = NULL;

  if (!PyArg_ParseTupleAndKeywords(args, keywds, "s",
                                   const_cast<char **>(kRemoveUserKWlist),
                                   &nameStr)) {
    // PyArg_ParseTuple will set the error status.
    return NULL;
  }
  if (!AppConfigManager::instance()->delUser(nameStr)) {
    PyErr_Format(PyExc_ValueError, "Py%s.delUser: user '%s' does not exist.",
                 PYRIDE_ROBOT_MODEL, nameStr);
    return NULL;
  }
  Py_RETURN_NONE;
}

/*! \typedef changeUserPassword(user_name, old_password, new_password)
 *  \memberof ROBOT_MODEL_DOXYGEN.
 *  \brief Change an existing remote user's password.
 *  \param str user_name name.
 *  \param str old_password.
 *  \param str new_password.
 *  \return None.
 */
/**@}*/
static const char *kChangeUserPasswordKWlist[] = {"name", "old_password",
                                                  "new_password", NULL};

static PyObject *PyModule_ChangeUserPassword(PyObject *self, PyObject *args,
                                             PyObject *keywds) {
  (void)self;
  char *nameStr = NULL;
  char *newPasswordPtr = NULL;
  char *oldPasswordPtr = NULL;

  if (!PyArg_ParseTupleAndKeywords(args, keywds, "sss",
                                   const_cast<char **>(
                                       kChangeUserPasswordKWlist),
                                   &nameStr, &oldPasswordPtr,
                                   &newPasswordPtr)) {
    // PyArg_ParseTuple will set the error status.
    return NULL;
  }
  if (!AppConfigManager::instance()->changeUserPassword(nameStr, oldPasswordPtr,
                                                        newPasswordPtr)) {
    PyErr_Format(
        PyExc_ValueError,
        "Py%s.changeUserPassword: invalid user name and password combination."
        "Make sure you have correct user name and old password, new password "
        "is longer than four characters.",
        PYRIDE_ROBOT_MODEL);
    return NULL;
  }
  Py_RETURN_NONE;
}

/** @name Timer Management Functions
 *
 */
/**@{*/
/*! \typedef addTimer(init_start, repeats, interval)
 *  \memberof ROBOT_MODEL_DOXYGEN.
 *  \brief Add a timer object
 *  \param float init_start. Initial start time (in seconds, precision to 10th
 * of a second) after the method is called. \param long repeats. A number of
 * times the timer shall be called. -1 means infinite. \param float interval.
 * Time interval (in seconds, precision to 10th of a second) between timer
 * callbacks. \return long The ID of the timer object.
 */
static const char *kAddTimerKWlist[] = {"initial_time", "repeats",
                                        "interval", NULL};

static PyObject *PyModule_AddTimer(PyObject *self, PyObject *args,
                                   PyObject *keywds) {
  (void)self;
  float initTime;
  long repeats = 0;
  float interval = 1.0;

  if (!PyArg_ParseTupleAndKeywords(args, keywds, "f|lf",
                                   const_cast<char **>(kAddTimerKWlist),
                                   &initTime, &repeats, &interval)) {
    // PyArg_ParseTuple will set the error status.
    return NULL;
  }
  if (initTime <= 0) {
    PyErr_Format(PyExc_ValueError,
                 "Py%s.addTimer: invalid initial invoking time."
                 "The first argument must be greater than zero.",
                 PYRIDE_ROBOT_MODEL);
    return NULL;
  }
  long timerID =
      ServerDataProcessor::instance()->addTimer(initTime, repeats, interval);

  g_PyModuleTimerList.push_back(timerID);

  return Py_BuildValue("l", timerID);
}

/*! \typedef removeTimer(timer_id)
 *  \memberof ROBOT_MODEL_DOXYGEN.
 *  \brief Remove a timer object.
 *  \param long timer_id. ID of the timer object pending for removal.
 *  \return None.
 */
static const char *kRemoveTimerKWlist[] = {"timer_id", NULL};

static PyObject *PyModule_RemoveTimer(PyObject *self, PyObject *args,
                                      PyObject *keywds) {
  (void)self;
  long timerID;

  if (!PyArg_ParseTupleAndKeywords(args, keywds, "l",
                                   const_cast<char **>(kRemoveTimerKWlist),
                                   &timerID)) {
    // PyArg_ParseTuple will set the error status.
    return NULL;
  }
  if (timerID <= 0) {
    PyErr_Format(PyExc_ValueError,
                 "Py%s.removeTimer: invalid timer ID."
                 "The ID must be greater than zero.",
                 PYRIDE_ROBOT_MODEL);
    return NULL;
  }
  bool found = false;
  std::vector<long>::iterator iter;
  for (iter = g_PyModuleTimerList.begin(); iter != g_PyModuleTimerList.end();
       iter++) {
    if (*iter == timerID) {
      found = true;
      break;
    }
  }
  if (!found) {
    PyErr_Format(PyExc_ValueError, "Py%s.removeTimer: unknown timer ID %d.",
                 PYRIDE_ROBOT_MODEL, (int)timerID);
    return NULL;
  }
  g_PyModuleTimerList.erase(iter);
  ServerDataProcessor::instance()->delTimer(timerID);

  Py_RETURN_NONE;
}

/*! \typedef isTimerRunning(timer_id)
 *  \memberof ROBOT_MODEL_DOXYGEN.
 *  \brief Check whether a timer object is still alive.
 *  \param long timer_id. ID of the timer object.
 *  \return True = timer is alive; False = timer is dead.
 */
static const char *kIsTimerRunningKWlist[] = {"timer_id", NULL};

static PyObject *PyModule_IsTimerRunning(PyObject *self, PyObject *args,
                                         PyObject *keywds) {
  (void)self;
  long timerID;

  if (!PyArg_ParseTupleAndKeywords(args, keywds, "l",
                                   const_cast<char **>(kIsTimerRunningKWlist),
                                   &timerID)) {
    // PyArg_ParseTuple will set the error status.
    return NULL;
  }
  if (timerID <= 0) {
    PyErr_Format(PyExc_ValueError,
                 "Py%s.isTimerRunning: invalid timer ID."
                 "The ID must be greater than zero.",
                 PYRIDE_ROBOT_MODEL);
    return NULL;
  }
  if (ServerDataProcessor::instance()->isTimerRunning(timerID)) {
    Py_RETURN_TRUE;
  } else {
    Py_RETURN_FALSE;
  }
}

/*! \typedef isTimerExecuting(timer_id)
 *  \memberof ROBOT_MODEL_DOXYGEN.
 *  \brief Check whether a timer object is in execution mode.
 *  \param long timer_id. ID of the timer object.
 *  \return True = timer is executing code; False = timer is in hibernation.
 */
static const char *kIsTimerExecutingKWlist[] = {"timer_id", NULL};

static PyObject *PyModule_IsTimerExecuting(PyObject *self, PyObject *args,
                                           PyObject *keywds) {
  (void)self;
  long timerID;

  if (!PyArg_ParseTupleAndKeywords(args, keywds, "l",
                                   const_cast<char **>(
                                       kIsTimerExecutingKWlist),
                                   &timerID)) {
    // PyArg_ParseTuple will set the error status.
    return NULL;
  }
  if (timerID <= 0) {
    PyErr_Format(PyExc_ValueError,
                 "Py%s.isTimerExecuting: invalid timer ID."
                 "The ID must be greater than zero.",
                 PYRIDE_ROBOT_MODEL);
    return NULL;
  }
  if (ServerDataProcessor::instance()->isTimerExecuting(timerID)) {
    Py_RETURN_TRUE;
  } else {
    Py_RETURN_FALSE;
  }
}

/*! \typedef removeAllTimers()
 *  \memberof ROBOT_MODEL_DOXYGEN.
 *  \brief Remove all timer objects in the system.
 *  \return None.
 */
/**@}*/
static PyObject *PyModule_RemoveAllTimers(PyObject *self) {
  (void)self;
  for (size_t i = 0; i < g_PyModuleTimerList.size(); i++) {
    ServerDataProcessor::instance()->delTimer(g_PyModuleTimerList[i]);
  }
  g_PyModuleTimerList.clear();
  Py_RETURN_NONE;
}

static PyObject *PyModule_ActiveVideoObjects(PyObject *self) {
  (void)self;
  std::vector<std::string> deviceList;

  int nofdevice =
      ServerDataProcessor::instance()->activeVideoObjectList(deviceList);

  PyObject *retList = PyList_New(nofdevice);
  PyObject *item = NULL;
  for (int i = 0; i < nofdevice; i++) {
    item = Py_BuildValue("s", deviceList[i].c_str());
    PyList_SetItem(retList, i, item);
  }
  return retList;
}

static const char *kDispatchVideoKWlist[] = {"devidx", "host", "port",
                                             "todispatch", "lease", NULL};
static const char *kDispatchAudioKWlist[] = {"host", "port", "todispatch",
                                             NULL};

// Resolve a video destination host (name first, then numeric IPv4).
static bool resolveVideoHost(const char *hostname, struct sockaddr_in &cAddr) {
  unsigned long saddr = 0;
  struct hostent *hostInfo = gethostbyname(hostname);

  memset(&cAddr, 0, sizeof(cAddr));
  cAddr.sin_family = AF_INET;
  if (hostInfo) {
    memcpy((char *)&cAddr.sin_addr, hostInfo->h_addr, hostInfo->h_length);
    return true;
  }
#ifdef WIN32
  saddr = inet_addr(hostname);
  if (saddr == INADDR_NONE) {
    return false;
  }
  cAddr.sin_addr.s_addr = saddr;
#else
  if (inet_pton(AF_INET, hostname, &saddr) != 1) {
    return false;
  }
  cAddr.sin_addr.s_addr = (in_addr_t)saddr;
#endif
  return true;
}

static PyObject *PyModule_DispatchVideoData(PyObject *self, PyObject *args,
                                            PyObject *keywds) {
  (void)self;
  int devid = -1;
  char *hostname = NULL;
  int port = 0;
  PyObject *isYesObj = NULL;
  int lease_seconds = 0;

  if (!PyArg_ParseTupleAndKeywords(args, keywds, "isiO|i",
                                   (char **)kDispatchVideoKWlist, &devid,
                                   &hostname, &port, &isYesObj,
                                   &lease_seconds) ||
      !PyBool_Check(isYesObj)) { // PyArg_ParseTuple will set the error status.
    PyErr_Format(PyExc_ValueError,
                 "Py%s.dispatchVideoTo: invalid keyworded input parameters.",
                 PYRIDE_ROBOT_MODEL);
    return NULL;
  }

  if (devid < 0) {
    PyErr_Format(PyExc_ValueError,
                 "Py%s.dispatchVideoTo: selected device index must be a "
                 "non-negative number.",
                 PYRIDE_ROBOT_MODEL);
    return NULL;
  }

  struct sockaddr_in cAddr;
  if (!resolveVideoHost(hostname, cAddr)) {
    PyErr_Format(PyExc_ValueError,
                 "Py%s.dispatchVideoTo: unable to resolve host %s.",
                 PYRIDE_ROBOT_MODEL, hostname);
    return NULL;
  }

  if (port < 20000 || port > 55000) {
    PyErr_Format(
        PyExc_ValueError,
        "Py%s.dispatchVideoTo: remote host port must be greater than 20000.",
        PYRIDE_ROBOT_MODEL);
    return NULL;
  }

  if (lease_seconds < 0) {
    PyErr_Format(PyExc_ValueError,
                 "Py%s.dispatchVideoTo: lease must be zero or a positive "
                 "number of seconds.",
                 PYRIDE_ROBOT_MODEL);
    return NULL;
  }
  if (lease_seconds > 3600) {
    lease_seconds = 3600;
  }

  if (ServerDataProcessor::instance()->dispatchVideoDataTo(
          devid, cAddr, (short)port, PyObject_IsTrue(isYesObj),
          lease_seconds)) {
    // Return the resolved destination so the caller can stop/renew exactly
    // the address PyRIDE registered (a configured hostname may resolve
    // differently on the two hosts).
    char hostbuf[INET_ADDRSTRLEN] = {0};
    if (inet_ntop(AF_INET, &cAddr.sin_addr, hostbuf, sizeof(hostbuf))) {
      return PyUnicode_FromFormat("%s:%d", hostbuf, static_cast<int>(port));
    }
    Py_RETURN_NONE;
  } else {
    PyErr_Format(
        PyExc_SystemError,
        "Py%s.dispatchVideoTo: %s dispatching video data to %s failed.",
        PYRIDE_ROBOT_MODEL, PyObject_IsTrue(isYesObj) ? "start" : "stop",
        hostname);
    return NULL;
  }
}

/*! \typedef refreshVideoLease( devidx, host, port, lease )
 *  \memberof ROBOT_MODEL_DOXYGEN.
 *  \brief Refresh an existing video destination lease.
 *
 *  Atomic heartbeat operation: it never creates a destination. Returns True
 *  when the (devidx, host, port) destination was registered and its lease was
 *  extended, False when it is gone (force-stopped or expired). A console uses
 *  this while it is watching so a force stop cannot be undone by a heartbeat.
 *  \param int devidx. Index of the video object.
 *  \param str host. Destination host (as registered).
 *  \param int port. Destination UDP port.
 *  \param int lease. Lease length in seconds.
 *  \return bool.
 */
static const char *kRefreshVideoKWlist[] = {"devidx", "host", "port", "lease",
                                            NULL};

static PyObject *PyModule_RefreshVideoLease(PyObject *self, PyObject *args,
                                            PyObject *keywds) {
  (void)self;
  int devid = -1;
  char *hostname = NULL;
  int port = 0;
  int lease_seconds = 0;

  if (!PyArg_ParseTupleAndKeywords(
          args, keywds, "isii",
          const_cast<char **>(kRefreshVideoKWlist), &devid, &hostname, &port,
          &lease_seconds)) {
    // PyArg_ParseTuple will set the error status.
    return NULL;
  }

  if (devid < 0) {
    PyErr_Format(PyExc_ValueError,
                 "Py%s.refreshVideoLease: selected device index must be a "
                 "non-negative number.",
                 PYRIDE_ROBOT_MODEL);
    return NULL;
  }
  if (port < 20000 || port > 55000) {
    PyErr_Format(PyExc_ValueError,
                 "Py%s.refreshVideoLease: remote host port must be greater "
                 "than 20000.",
                 PYRIDE_ROBOT_MODEL);
    return NULL;
  }
  if (lease_seconds <= 0) {
    PyErr_Format(PyExc_ValueError,
                 "Py%s.refreshVideoLease: lease must be a positive number of "
                 "seconds.",
                 PYRIDE_ROBOT_MODEL);
    return NULL;
  }
  if (lease_seconds > 3600) {
    lease_seconds = 3600;
  }

  struct sockaddr_in cAddr;
  if (!resolveVideoHost(hostname, cAddr)) {
    PyErr_Format(PyExc_ValueError,
                 "Py%s.refreshVideoLease: unable to resolve host %s.",
                 PYRIDE_ROBOT_MODEL, hostname);
    return NULL;
  }

  if (ServerDataProcessor::instance()->refreshVideoLease(
          devid, cAddr, (short)port, lease_seconds)) {
    Py_RETURN_TRUE;
  }
  Py_RETURN_FALSE;
}

/*! \typedef stopVideoStream( devidx )
 *  \memberof ROBOT_MODEL_DOXYGEN.
 *  \brief Stop streaming a video object to every remote host.
 *
 *  Unlike dispatchVideoTo(..., todispatch=False), which removes one specific
 *  destination, this tears down every RTP destination registered for the
 *  device and the underlying image subscription. It is the console's Force
 *  stop: normal Stop is per-destination so another viewer keeps its stream.
 *  \param int devidx. Index of the video object.
 *  \return None
 */
static const char *kStopVideoKWlist[] = {"devidx", NULL};

static PyObject *PyModule_StopVideoStream(PyObject *self, PyObject *args,
                                          PyObject *keywds) {
  (void)self;
  int devid = -1;

  if (!PyArg_ParseTupleAndKeywords(args, keywds, "i",
                                   const_cast<char **>(kStopVideoKWlist),
                                   &devid)) {
    // PyArg_ParseTuple will set the error status.
    return NULL;
  }

  if (devid < 0) {
    PyErr_Format(PyExc_ValueError,
                 "Py%s.stopVideoStream: selected device index must be a "
                 "non-negative number.",
                 PYRIDE_ROBOT_MODEL);
    return NULL;
  }

  if (ServerDataProcessor::instance()->stopAllVideoData(devid)) {
    Py_RETURN_NONE;
  }
  PyErr_Format(PyExc_SystemError,
               "Py%s.stopVideoStream: stopping video data on device %d failed.",
               PYRIDE_ROBOT_MODEL, devid);
  return NULL;
}

/*! \typedef listVideoStreamDestinations( devidx )
 *  \memberof ROBOT_MODEL_DOXYGEN.
 *  \brief List the remote hosts a video object is currently streaming to.
 *
 *  Returns one "host:port" string per registered RTP destination. An empty
 *  list means the image subscription is stopped (or no client is watching).
 *  Use it to diagnose a stream that keeps running after Stop: a non-empty
 *  list names the destination that is keeping it alive.
 *  \param int devidx. Index of the video object.
 *  \return list of destination strings.
 */
static const char *kListVideoDestinationsKWlist[] = {"devidx", NULL};

static PyObject *PyModule_ListVideoDestinations(PyObject *self, PyObject *args,
                                                PyObject *keywds) {
  (void)self;
  int devid = -1;

  if (!PyArg_ParseTupleAndKeywords(
          args, keywds, "i",
          const_cast<char **>(kListVideoDestinationsKWlist), &devid)) {
    // PyArg_ParseTuple will set the error status.
    return NULL;
  }

  if (devid < 0) {
    PyErr_Format(PyExc_ValueError,
                 "Py%s.listVideoStreamDestinations: selected device index "
                 "must be a non-negative number.",
                 PYRIDE_ROBOT_MODEL);
    return NULL;
  }

  std::vector<std::string> destinations;
  if (!ServerDataProcessor::instance()->listVideoDestinations(devid,
                                                              destinations)) {
    PyErr_Format(PyExc_ValueError,
                 "Py%s.listVideoStreamDestinations: video device index %d is "
                 "out of range.",
                 PYRIDE_ROBOT_MODEL, devid);
    return NULL;
  }

  PyObject *destList = PyList_New(static_cast<Py_ssize_t>(destinations.size()));
  if (!destList) {
    return NULL;
  }
  for (size_t i = 0; i < destinations.size(); ++i) {
    PyObject *item = PyUnicode_FromString(destinations[i].c_str());
    if (!item) {
      Py_DECREF(destList);
      return NULL;
    }
    PyList_SET_ITEM(destList, static_cast<Py_ssize_t>(i), item);
  }
  return destList;
}

static PyObject *PyModule_DispatchAudioData(PyObject *self, PyObject *args,
                                            PyObject *keywds) {
  (void)self;
  char *hostname = NULL;
  int port = 0;
  PyObject *isYesObj = NULL;

  if (!PyArg_ParseTupleAndKeywords(args, keywds, "siO",
                                   (char **)kDispatchAudioKWlist, &hostname,
                                   &port, &isYesObj) ||
      !PyBool_Check(isYesObj)) { // PyArg_ParseTuple will set the error status.
    PyErr_Format(PyExc_ValueError,
                 "Py%s.dispatchAudioTo: invalid keyworded input parameters.",
                 PYRIDE_ROBOT_MODEL);
    return NULL;
  }

  unsigned long saddr = 0;
  struct hostent *hostInfo = gethostbyname(hostname); // try resolve name first
  if (!hostInfo) {
#ifdef WIN32
    saddr = inet_addr(host);
    if (saddr == INADDR_NONE) {
#else
    if (inet_pton(AF_INET, hostname, &saddr) != 1) {
#endif
      PyErr_Format(PyExc_ValueError,
                   "Py%s.dispatchAudioTo: unable to resolve host %s.",
                   PYRIDE_ROBOT_MODEL, hostname);
      return NULL;
    }
  }

  struct sockaddr_in cAddr;
  cAddr.sin_family = AF_INET;
  if (hostInfo) {
    memcpy((char *)&cAddr.sin_addr, hostInfo->h_addr, hostInfo->h_length);
  } else {
#ifdef WIN32
    cAddr.sin_addr.s_addr = saddr;
#else
    cAddr.sin_addr.s_addr = (in_addr_t)saddr;
#endif
  }

  if (port < 20000 || port > 55000) {
    PyErr_Format(
        PyExc_ValueError,
        "Py%s.dispatchAudioTo: remote host port must be greater than 20000.",
        PYRIDE_ROBOT_MODEL);
    return NULL;
  }

  if (ServerDataProcessor::instance()->dispatchAudioDataTo(
          cAddr, (short)port, PyObject_IsTrue(isYesObj))) {
    Py_RETURN_NONE;
  } else {
    PyErr_Format(
        PyExc_SystemError,
        "Py%s.dispatchAudioTo: %s dispatching video data to %s failed.",
        PYRIDE_ROBOT_MODEL, PyObject_IsTrue(isYesObj) ? "start" : "stop",
        hostname);
    return NULL;
  }
}

/*! \typedef setTeamMemberID(member_id, team_id)
 *  \memberof ROBOT_MODEL_DOXYGEN.
 *  \brief Sets the ID number of the robot.
 *
 *  The robot can be assigned as a member
 *  of blue team (number 1) or pink team (number 2). This facilitates robot to
 *  robot communication.
 *  \note This function is inherited from robot soccer competition
 *  code for NAO.
 *  \param int member_id. Must be a non-negative integer.
 *  \param int team_id. Must be either 1 (blue team) or 2 (pink team).
 *  \return None.
 */

/*! \typedef say(text)
 *  \memberof ROBOT_MODEL_DOXYGEN.
 *  \brief Use Text-to-Speech system to say the input text.
 *  \param str text. Text to be spoken by the robot.
 *  \return None.
 */

/*! \typedef sendTeamMessage( message )
 *  \memberof ROBOT_MODEL_DOXYGEN.
 *  \brief Broadcast a message to other robots in the same team (colour).
 *
 *  \param str message. A text based message.
 *  \return None
 *  \note (legacy) This is based on the team colour assignment defined in
 * pyrideconfig.xml
 */

#undef INCLUDE_COMMON_PYMODULE_MEHTODS
#endif
